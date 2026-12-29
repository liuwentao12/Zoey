#include "lamp.h"
#include <QUuid>

namespace zoey {
Lamp::Lamp(QObject *parent) : QObject(parent)
{
    live.setSingleShot(true);
    deadline.setSingleShot(true);
    connect(&live,&QTimer::timeout,this,&Lamp::offline);
    connect(&deadline,&QTimer::timeout,this,[this] { finish(false,"确认超时，执行结果未知"); });
    connect(&transport,&Transport::connected,this,[this](bool up) {
        broker=up;
        if (!up) offline();
        else emit changed();
    },Qt::QueuedConnection);
    connect(&transport,&Transport::received,this,[this](QByteArray topic,QByteArray data) {
        if (!broker) return;
        if (topic=="zoey/v1/lamp/state") {
            if (data=="OFFLINE") { offline(); return; }
            if (data!="ON" && data!="OFF") return;
            on=data=="ON";
            live.start(12000);
            emit changed();
        } else if (topic=="zoey/v1/lamp/ack" && !pending.isEmpty() && data.startsWith(pending+":")) {
            const auto value=data.mid(pending.size()+1);
            if (value!="ON" && value!="OFF" && value!="ERROR") return;
            if (value=="ERROR") { finish(false,"节点执行失败"); return; }
            on=value=="ON";
            live.start(12000);
            if (on!=wanted) finish(false,"回执与目标不一致");
            else finish(true,on?"节点确认已开灯":"节点确认已关灯");
        }
    },Qt::QueuedConnection);
    transport.start(qEnvironmentVariable("ZOEY_MQTT_HOST","127.0.0.1").toUtf8(),
                    qEnvironmentVariable("ZOEY_MQTT_PORT","1883").toInt());
}
QString Lamp::description() const
{
    if (!broker) return "MQTT 未连接";
    if (!online()) return "等待台灯上线";
    if (!available()) return "正在等待节点确认…";
    return on ? "台灯在线 · 已开启" : "台灯在线 · 已关闭";
}
void Lamp::finish(bool success,const QString &detail)
{
    pending.clear();
    deadline.stop();
    emit changed();
    emit result(success,detail);
}
void Lamp::offline()
{
    live.stop();
    if (!pending.isEmpty()) finish(false,"节点断开，执行结果未知");
    else emit changed();
}
void Lamp::request(bool target)
{
    if (!available()) { emit result(false,description()); return; }
    wanted=target;
    pending=QUuid::createUuid().toRfc4122().toHex();
    if (!transport.publish("zoey/v1/lamp/set",pending+(target?":ON":":OFF"))) {
        finish(false,"命令未发出");
        return;
    }
    deadline.start(4000);
    emit changed();
}
}
