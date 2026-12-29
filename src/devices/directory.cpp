#include "directory.h"
#include "device.h"
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace zoey {
namespace {
constexpr int limit = 128;
}
Directory::Directory(const QString &path, const QString &scope, QObject *parent)
    : QObject(parent), scope(scope),
      db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString()))
{
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=100");
    if (db.open()) restore();
    connect(&transport, &Transport::received, this, &Directory::observe, Qt::QueuedConnection);
    connect(&transport, &Transport::connected, this, [this](bool up) {
        if (up) return;
        for (auto &entry : records) entry.seen.invalidate();
        emit changed();
    }, Qt::QueuedConnection);
    connect(&expiry, &QTimer::timeout, this, [this] {
        bool expired = false;
        for (auto &entry : records) {
            if (entry.seen.isValid() && !entry.fresh()) {
                entry.seen.invalidate();
                expired = true;
            }
        }
        if (expired) emit changed();
    });
    expiry.start(1000);
}

Directory::~Directory()
{
    const auto name = db.connectionName();
    db.close();
    db = QSqlDatabase();
    if (!name.isEmpty()) QSqlDatabase::removeDatabase(name);
}

void Directory::listen(const QByteArray &host, int port)
{
    transport.start("zoey/v1/+/capabilities", host, port);
}

void Directory::restore()
{
    QSqlQuery q(db);
    if (!q.exec("CREATE TABLE IF NOT EXISTS nodes (broker TEXT NOT NULL, id TEXT NOT NULL, "
                "caps TEXT NOT NULL, PRIMARY KEY(broker,id))")) return;
    if (!q.prepare("SELECT id,caps FROM nodes WHERE broker=? LIMIT ?")) return;
    q.addBindValue(scope);
    q.addBindValue(limit);
    if (!q.exec()) return;
    while (q.next()) {
        const auto id = q.value(0).toByteArray();
        const auto caps = q.value(1).toByteArray();
        if (Device::validId(id) && Device::validCapabilities(caps))
            records[id].capabilities = caps;
    }
    writable = true;
}

void Directory::save(const QByteArray &id, const QByteArray &caps)
{
    if (!writable) return;
    QSqlQuery q(db);
    if (!q.prepare("INSERT OR REPLACE INTO nodes(broker,id,caps) VALUES(?,?,?)")) {
        writable = false;
        return;
    }
    q.addBindValue(scope);
    q.addBindValue(QString::fromLatin1(id));
    q.addBindValue(QString::fromLatin1(caps));
    writable = q.exec();
}

void Directory::observe(const QByteArray &topic, const QByteArray &payload)
{
    const auto parts = topic.split('/');
    if (parts.size() != 4 || parts[0] != "zoey" || parts[1] != "v1" ||
        parts[3] != "capabilities" || !Device::validId(parts[2]) ||
        !Device::validCapabilities(payload)) return;
    const auto &id = parts[2];
    if (!records.contains(id) && records.size() >= limit) return;
    auto &entry = records[id];
    const bool updated = entry.capabilities != payload;
    const bool notify = updated || !entry.fresh();
    entry.seen.start();
    if (updated) {
        entry.capabilities = payload;
        save(id, payload);
    }
    if (notify) emit changed();
}
}
