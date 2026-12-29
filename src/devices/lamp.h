#pragma once
#include "mqtt/transport.h"
#include <QTimer>

namespace zoey {
class Lamp : public QObject {
    Q_OBJECT
public:
    explicit Lamp(QObject *parent=nullptr);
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
    QByteArray pending;
    Transport transport;
};
}
