#include "device.h"
#include <QUuid>

namespace zoey {
bool Device::validId(const QByteArray &id)
{
    if (id.isEmpty() || id.size() > 32) return false;
    for (const char c : id) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') continue;
        return false;
    }
    return true;
}

QList<QByteArray> Device::parseIds(const QByteArray &input)
{
    QList<QByteArray> ids;
    for (const auto &id : input.split(',')) {
        if (!validId(id) || ids.contains(id) || ids.size() >= 16) return {};
        ids.append(id);
    }
    return ids;
}

Device::Device(QObject *parent)
    : Device(qEnvironmentVariable("ZOEY_DEVICE_ID", "node-01").toUtf8(), parent)
{}

Device::Device(const QByteArray &id, QObject *parent)
    : QObject(parent), deviceId(id),
      root("zoey/v1/" + deviceId + "/")
{
    if (!validId(deviceId)) return;
    switchLease.setSingleShot(true);
    connect(&switchLease, &QTimer::timeout, this, &Device::changed);
    live.setSingleShot(true);
    deadline.setSingleShot(true);
    connect(&live,&QTimer::timeout,this,&Device::offline);
    connect(&deadline,&QTimer::timeout,this,[this] { finish(false,"确认超时，执行结果未知"); });
    connect(&transport,&Transport::connected,this,[this](bool up) {
        broker=up;
        if (!up) offline();
        else emit changed();
    },Qt::QueuedConnection);
    connect(&transport,&Transport::received,this,[this](QByteArray topic,QByteArray data) {
        if (!broker) return;
        if (topic == root + "capabilities") {
            if (data == "state,switch") switchLease.start(12000);
            else switchLease.stop();
            emit changed();
        } else if (topic==root + "state") {
            if (data=="OFFLINE") { offline(); return; }
            if (data!="ON" && data!="OFF") return;
            on=data=="ON";
            live.start(12000);
            emit changed();
        } else if (topic==root + "ack" && !pending.isEmpty() && data.startsWith(pending+":")) {
            const auto value=data.mid(pending.size()+1);
            if (value!="ON" && value!="OFF" && value!="ERROR") return;
            if (value=="ERROR") { finish(false,"节点执行失败"); return; }
            on=value=="ON";
            live.start(12000);
            if (on!=wanted) finish(false,"回执与目标不一致");
            else finish(true,on?"节点确认已开启":"节点确认已关闭");
        }
    },Qt::QueuedConnection);
    transport.start(root + "+", qEnvironmentVariable("ZOEY_MQTT_HOST","127.0.0.1").toUtf8(),
                    qEnvironmentVariable("ZOEY_MQTT_PORT","1883").toInt());
}
QString Device::description() const
{
    if (!validId(deviceId)) return "设备 ID 无效";
    if (!broker) return "MQTT 未连接";
    if (!online()) return "等待设备上线";
    if (!switchLease.isActive()) return on ? "只读 · 已开启" : "只读 · 已关闭";
    if (!available()) return "正在等待节点确认…";
    return on ? "设备在线 · 已开启" : "设备在线 · 已关闭";
}
void Device::finish(bool success,const QString &detail)
{
    pending.clear();
    deadline.stop();
    emit changed();
    emit result(success,detail);
}
void Device::offline()
{
    live.stop();
    switchLease.stop();
    if (!pending.isEmpty()) finish(false,"节点断开，执行结果未知");
    else emit changed();
}
void Device::request(bool target)
{
    if (!available()) { emit result(false,description()); return; }
    wanted=target;
    pending=QUuid::createUuid().toRfc4122().toHex();
    if (!transport.publish(root + "set",pending+(target?":ON":":OFF"))) {
        finish(false,"命令未发出");
        return;
    }
    deadline.start(4000);
    emit changed();
}
}
