#include "transport.h"
#include <mosquitto.h>
#include <cstring>

namespace zoey {
namespace {
struct Runtime {
    Runtime() { mosquitto_lib_init(); }
    ~Runtime() { mosquitto_lib_cleanup(); }
};
}
Transport::Transport(QObject *parent) : QObject(parent)
{
    static Runtime runtime;
    client=mosquitto_new(nullptr,true,this);
    if (!client) return;
    mosquitto_reconnect_delay_set(client,1,10,true);
    mosquitto_connect_callback_set(client,[](mosquitto *m,void *ctx,int rc) {
        auto *self = static_cast<Transport *>(ctx);
        const bool subscribed = rc == 0 &&
            mosquitto_subscribe(m, nullptr, self->subscription.constData(), 1) == 0;
        emit self->connected(subscribed);
    });
    mosquitto_disconnect_callback_set(client,[](mosquitto *,void *ctx,int) {
        emit static_cast<Transport*>(ctx)->connected(false);
    });
    mosquitto_message_callback_set(client,[](mosquitto *,void *ctx,const mosquitto_message *msg) {
        if (msg->retain || msg->payloadlen<=0 || msg->payloadlen>64 || std::strlen(msg->topic)>64) return;
        emit static_cast<Transport*>(ctx)->received(msg->topic,
            QByteArray(static_cast<const char*>(msg->payload),msg->payloadlen));
    });
}
void Transport::start(const QByteArray &root, const QByteArray &host,int port)
{
    if (!client || running) return;
    subscription = root + "+";
    const auto user=qgetenv("ZOEY_MQTT_USER"), pass=qgetenv("ZOEY_MQTT_PASSWORD");
    if (!user.isEmpty() && mosquitto_username_pw_set(client,user.constData(),pass.constData())) return;
    if (mosquitto_connect_async(client,host.constData(),port,15)==0)
        running=mosquitto_loop_start(client)==0;
}
bool Transport::publish(const QByteArray &topic,const QByteArray &payload)
{
    return running && mosquitto_publish(client,nullptr,topic.constData(),payload.size(),
        payload.constData(),1,false)==MOSQ_ERR_SUCCESS;
}
Transport::~Transport()
{
    if (!client) return;
    if (running) {
        mosquitto_disconnect(client);
        mosquitto_loop_stop(client,true);
    }
    mosquitto_destroy(client);
}
}
