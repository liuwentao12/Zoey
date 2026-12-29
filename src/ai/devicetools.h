#pragma once
#include <QJsonArray>
#include <QJsonObject>

namespace zoey::tools {
enum class Action { Invalid, Read, On, Off };

inline QJsonArray definitions(const QString &id, bool writable)
{
    const QJsonObject target{{"type","string"}, {"enum",QJsonArray{id}}};
    const auto tool = [&](const QString &name, const QString &description, bool write) {
        QJsonObject properties{{"device_id",target}};
        QJsonArray required{"device_id"};
        if (write) {
            properties["on"] = QJsonObject{{"type","boolean"}};
            required.append("on");
        }
        const QJsonObject parameters{{"type","object"}, {"properties",properties},
            {"required",required}, {"additionalProperties",false}};
        const QJsonObject function{{"name",name}, {"description",description}, {"parameters",parameters}};
        return QJsonObject{{"type","function"}, {"function",function}};
    };
    QJsonArray result{tool("get_device_state","查询当前设备在线状态和开关状态",false)};
    if (writable)
        result.append(tool("set_device_power","建议打开或关闭当前设备，需用户确认",true));
    return result;
}

inline Action validate(const QString &name, const QJsonObject &args, const QString &id, bool writable)
{
    if (id.isEmpty() || args.value("device_id").toString() != id) return Action::Invalid;
    if (name == "get_device_state" && args.size() == 1) return Action::Read;
    if (name == "set_device_power" && writable && args.size() == 2 && args.value("on").isBool())
        return args.value("on").toBool() ? Action::On : Action::Off;
    return Action::Invalid;
}
}
