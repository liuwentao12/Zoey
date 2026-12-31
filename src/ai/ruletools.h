#pragma once

#include "devices/automation.h"
#include <QJsonArray>
#include <QJsonObject>

namespace zoey::ruletools {
// A snapshot of enrolled devices with fresh state / control capability.
// Model arguments must match the snapshot and are checked again before saving.
struct Catalog {
    QStringList sources;
    QStringList targets;
};

inline Catalog catalog(const QList<Device *> &nodes)
{
    Catalog result;
    for (auto *node : nodes) {
        if (!node->online()) continue;
        const auto id = QString::fromLatin1(node->id());
        result.sources.append(id);
        if (node->available()) result.targets.append(id);
    }
    return result;
}

inline QJsonArray definitions(const Catalog &devices)
{
    const auto id = [](const QStringList &values) {
        return QJsonObject{{"type","string"},{"enum",QJsonArray::fromStringList(values)}};
    };
    const QJsonObject boolean{{"type","boolean"}};
    const auto tool = [](QString name, QString description, QJsonObject props, QJsonArray required) {
        return QJsonObject{{"type","function"},{"function",QJsonObject{
            {"name",name},{"description",description},{"parameters",QJsonObject{
                {"type","object"},{"properties",props},{"required",required},{"additionalProperties",false}}}}}};
    };
    const QJsonObject actionItem{{"type","object"},
        {"properties",QJsonObject{{"target",id(devices.targets)},{"on",boolean}}},
        {"required",QJsonArray{"target","on"}},{"additionalProperties",false}};
    const QJsonObject actions{{"target",id(devices.targets)},{"on",boolean},
        {"additional_actions",QJsonObject{{"type","array"},{"items",actionItem},
            {"minItems",1},{"maxItems",Rule::MaxActions-1},
            {"description","其他独立开关动作；不同设备，不可与首个 target 重复；不需要时省略"}}}};
    auto daily=actions;
    daily["time"]=QJsonObject{{"type","string"},{"description","24 小时制，HH:mm"}};
    QJsonObject edge=actions;
    if (!devices.sources.isEmpty()) {
        daily["source"]=id(devices.sources);
        daily["when_on"]=boolean;
        edge["source"]=id(devices.sources);
        edge["when_on"]=boolean;
        const QJsonObject conditions{{"type","array"},{"minItems",1},
            {"maxItems",Rule::MaxAdditionalConditions},
            {"description","附加 AND 状态条件，均须同时满足；不是触发器；不需要时省略"},
            {"items",QJsonObject{{"type","object"},
                {"properties",QJsonObject{{"source",id(devices.sources)},{"when_on",boolean}}},
                {"required",QJsonArray{"source","when_on"}},{"additionalProperties",false}}}};
        daily["additional_conditions"]=conditions;
        edge["additional_conditions"]=conditions;
    }
    QJsonArray result;
    if (!devices.targets.isEmpty()) {
        result.append(tool("daily_rule","每天固定时间执行一个或多个独立开关动作，可选 AND 状态条件（source 与 when_on 必须成对）",
            daily,{"time","target","on"}));
        if (!devices.sources.isEmpty())
            result.append(tool("edge_rule","某设备状态变化到指定状态时执行其他设备的独立开关动作",
                edge,{"source","when_on","target","on"}));
    }
    result.append(tool("clarify_rule","设备、时间、动作、条件不明确，或要求不受支持时，请用户澄清",
        {{"question",QJsonObject{{"type","string"}}}},{"question"}));
    return result;
}

inline QString clarification(const QString &name,const QJsonObject &args)
{
    if (name!="clarify_rule" || args.size()!=1 || !args.value("question").isString()) return {};
    const auto question=args.value("question").toString().trimmed();
    return question.size()<=160 ? question : QString{};
}

// No model text becomes a command or an enabled rule. Return a disabled typed draft only.
inline bool parse(const QString &name,const QJsonObject &args,const Catalog &devices,Rule *draft,QString *error)
{
    const auto fail=[&](const QString &message) {
        if (error) *error=message;
        return false;
    };
    if (name!="daily_rule" && name!="edge_rule")
        return fail("未识别的规则类型，请明确单条规则。");
    const bool daily=name=="daily_rule";
    const bool guard=args.contains("source") || args.contains("when_on");
    const int count=(daily ? 3 : 2)+(guard ? 2 : 0)+(args.contains("additional_actions")?1:0)+(args.contains("additional_conditions")?1:0);
    if (args.size()!=count || !args.value("target").isString() || !args.value("on").isBool() ||
        (!daily && !guard) || (guard && (!args.value("source").isString() || !args.value("when_on").isBool())))
        return fail("规则参数不完整或包含不支持的字段，请明确时间、设备和开关动作。");
    const auto target=args.value("target").toString();
    const auto source=args.value("source").toString();
    if (!devices.targets.contains(target) || (guard && !devices.sources.contains(source)))
        return fail("设备不在已登记且可用的能力清单中，请核对 ID 和在线状态。");
    Rule next;
    if (daily) {
        if (!args.value("time").isString()) return fail("需要明确的每日时间。");
        const auto time=args.value("time").toString();
        next.time=QTime::fromString(time,"HH:mm");
        if (!next.time.isValid() || next.time.toString("HH:mm")!=time)
            return fail("时间须为 24 小时制 HH:mm。");
    } else if (source==target) {
        return fail("状态联动的来源与目标不能是同一设备。");
    }
    next.target=target.toLatin1();
    next.turnOn=args.value("on").toBool();
    if (guard) {
        next.source=source.toLatin1();
        next.whenOn=args.value("when_on").toBool();
    }
    if (args.contains("additional_actions")) {
        const auto extras=args.value("additional_actions").toArray();
        if (extras.isEmpty() || extras.size()>=Rule::MaxActions)
            return fail("附加动作须包含 1 至 7 个有效开关动作。");
        QSet<QString> seen{target};
        for (const auto &entry:extras) {
            const auto a=entry.toObject();
            const auto id=a.value("target").toString();
            if (a.size()!=2 || !a.value("target").isString() || !a.value("on").isBool() ||
                !devices.targets.contains(id) || seen.contains(id) || (!daily && id==source))
                return fail("附加动作包含重复、未知、不支持或自联动的设备。");
            seen.insert(id);
            next.additionalActions.append({id.toLatin1(),a.value("on").toBool()});
        }
    }
    if (args.contains("additional_conditions")) {
        const auto conditions=args.value("additional_conditions").toArray();
        if (conditions.isEmpty() || conditions.size()>Rule::MaxAdditionalConditions)
            return fail("附加条件须包含 1 至 4 个设备状态条件。");
        QSet<QString> seen;
        if (guard) seen.insert(source);
        for (const auto &entry:conditions) {
            const auto c=entry.toObject();
            const auto id=c.value("source").toString();
            if (c.size()!=2 || !c.value("source").isString() || !c.value("when_on").isBool() ||
                !devices.sources.contains(id) || seen.contains(id))
                return fail("附加条件包含重复、未知或不支持的设备状态。");
            seen.insert(id);
            next.additionalConditions.append({id.toLatin1(),c.value("when_on").toBool()});
        }
    }
    if (draft) *draft=next;
    if (error) error->clear();
    return true;
}

inline bool current(const Rule &rule,const Catalog &devices)
{
    if (!rule.source.isEmpty() && !devices.sources.contains(QString::fromLatin1(rule.source))) return false;
    for (const auto &c:rule.additionalConditions)
        if (!devices.sources.contains(QString::fromLatin1(c.source))) return false;
    for (const auto &a:rule.actions())
        if (!devices.targets.contains(QString::fromLatin1(a.target))) return false;
    return true;
}
}
