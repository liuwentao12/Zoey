#pragma once
#include "mqtt/transport.h"
#include <QTimer>
#include <QList>

namespace zoey {
class Device : public QObject {
    Q_OBJECT
public:
    explicit Device(QObject *parent=nullptr);
    explicit Device(const QByteArray &id, QObject *parent=nullptr);
    static QList<QByteArray> parseIds(const QByteArray &input);
    static bool validId(const QByteArray &id);
    QByteArray id() const { return deviceId; }
    bool available() const { return live.isActive() && !deadline.isActive(); }
    bool online() const { return live.isActive(); }
    bool powered() const { return on; }
    QString description() const;
    void request(bool target);
signals:
    void changed();
    void result(bool success,QString detail);
private:
    void offline();
    void finish(bool success,const QString &detail);
    bool broker=false, on=false, wanted=false;
    QTimer live, deadline;
    const QByteArray deviceId;
    const QByteArray root;
    QByteArray pending;
    Transport transport;
};
}
