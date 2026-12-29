#pragma once
#include <QObject>
#include <QByteArray>
struct mosquitto;

namespace zoey {
class Transport final : public QObject {
    Q_OBJECT
public:
    explicit Transport(QObject *parent=nullptr);
    ~Transport() override;
    void start(const QByteArray &filter, const QByteArray &host, int port);
    bool publish(const QByteArray &topic, const QByteArray &payload);
signals:
    void connected(bool up);
    void received(QByteArray topic, QByteArray payload);
private:
    QByteArray subscription;
    mosquitto *client=nullptr;
    bool running=false;
};
}
