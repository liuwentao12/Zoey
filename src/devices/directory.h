#pragma once
#include "mqtt/transport.h"
#include <QMap>
#include <QTimer>
#include <QElapsedTimer>
#include <QSqlDatabase>

namespace zoey {
class Directory final : public QObject {
    Q_OBJECT
public:
    struct Entry {
        QByteArray capabilities;
        QElapsedTimer seen;
        bool fresh() const { return seen.isValid() && seen.elapsed() < 12000; }
    };
    explicit Directory(const QString &path, const QString &scope, QObject *parent = nullptr);
    ~Directory() override;
    void listen(const QByteArray &host, int port);
    const QMap<QByteArray, Entry> &entries() const { return records; }
    bool persistent() const { return writable; }
    void observe(const QByteArray &topic, const QByteArray &payload);
signals:
    void changed();
private:
    void restore();
    void save(const QByteArray &id, const QByteArray &caps);
    QMap<QByteArray, Entry> records;
    const QString scope;
    QSqlDatabase db;
    bool writable = false;
    QTimer expiry;
    Transport transport;
};
}
