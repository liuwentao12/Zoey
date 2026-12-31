#pragma once
#include "devices/device.h"
#include <QDateTime>
#include <QSettings>
#include <QSet>
#include <QMap>
#include <QStringList>
#include <functional>

namespace zoey {
struct RuleAction {
    QByteArray target;
    bool turnOn = true;
};
struct RuleCondition {
    QByteArray source;
    bool whenOn=true;
};
struct Rule {
    // Invalid time means an edge-triggered rule. A timed rule may also have a guard.
    QTime time;
    QByteArray source;
    bool whenOn = true;
    QByteArray target;
    bool turnOn = true;
    bool enabled = false;
    QDate lastRun;
    static constexpr int MaxActions=8;
    QList<RuleAction> additionalActions;
    static constexpr int MaxAdditionalConditions=4;
    QList<RuleCondition> additionalConditions;
    QList<RuleAction> actions() const {
        QList<RuleAction> result{{target,turnOn}};
        result.append(additionalActions);
        return result;
    }

    bool scheduled() const { return time.isValid(); }
    bool due(const QDateTime &now) const {
        return enabled && scheduled() && (!lastRun.isValid() || now.date()>lastRun) &&
            now.time().hour()==time.hour() && now.time().minute()==time.minute();
    }
    bool valid(const QList<QByteArray> &ids) const {
        if ((!scheduled() && source.isEmpty()) || (!source.isEmpty() && !ids.contains(source)) ||
            additionalActions.size()>=MaxActions || additionalConditions.size()>MaxAdditionalConditions) return false;
        QSet<QByteArray> conditions;
        if (!source.isEmpty()) conditions.insert(source);
        for (const auto &c:additionalConditions) {
            if (!Device::validId(c.source) || !ids.contains(c.source) || conditions.contains(c.source)) return false;
            conditions.insert(c.source);
        }
        QSet<QByteArray> seen;
        for (const auto &a:actions()) {
            if (!Device::validId(a.target) || !ids.contains(a.target) || seen.contains(a.target) ||
                (!scheduled() && source==a.target)) return false;
            seen.insert(a.target);
        }
        return true;
    }
    QString summary() const {
        QString trigger = scheduled() ? "每天 "+time.toString("HH:mm") : "当";
        if (!source.isEmpty()) trigger += " " + QString::fromLatin1(source) +
            (whenOn ? " 开启" : " 关闭");
        for (const auto &c:additionalConditions)
            trigger+=" 且 "+QString::fromLatin1(c.source)+(c.whenOn?" 开启":" 关闭");
        QStringList outputs;
        for (const auto &a:actions())
            outputs.append((a.turnOn ? "打开 " : "关闭 ")+QString::fromLatin1(a.target));
        return trigger+" → "+outputs.join("；");
    }
};

inline bool canEnable(const QList<Rule> &rules, const Rule &next, int skip=-1)
{
    QSet<QByteArray> reached;
    for (const auto &a:next.actions()) reached.insert(a.target);
    for (int i=0;i<rules.size();++i) {
        const auto &r = rules.at(i);
        if (i==skip || !r.enabled) continue;
        if (r.scheduled()==next.scheduled() && (r.scheduled() ? r.time.toString("HH:mm")==next.time.toString("HH:mm") :
            (r.source==next.source && r.whenOn==next.whenOn)))
            for (const auto &a:r.actions())
                if (reached.contains(a.target)) return false;
    }
    if (next.scheduled()) return true;
    int size;
    do {
        size = reached.size();
        for (int i=0;i<rules.size();++i) {
            const auto &r=rules.at(i);
            if (i!=skip && r.enabled && !r.scheduled() && reached.contains(r.source))
                for (const auto &a:r.actions()) reached.insert(a.target);
        }
    } while (size != reached.size());
    return !reached.contains(next.source);
}

class Automation : public QObject {
public:
    using Report = std::function<void(QString)>;
    Automation(const QList<Device *> &devices, const QString &key, Report report, QObject *parent)
        : QObject(parent), key(key), report(report)
    {
        for (auto *node : devices) {
            const auto id = node->id();
            nodes[id] = node;
            if (node->online()) previous[id] = node->powered();
            connect(node,&Device::changed,this,[this,node,id] {
                if (!node->online()) { previous.remove(id); return; }
                const bool value = node->powered();
                const bool changed = previous.contains(id) && previous.value(id)!=value;
                previous[id] = value;
                if (!changed) return;
                for (const auto &r : rules)
                    if (r.enabled && !r.scheduled() && r.source==id && r.whenOn==value)
                        dispatch(r);
            });
            connect(node,&Device::result,this,[this,id](bool,const QString &message) {
                if (pending.contains(id)) this->report(pending.take(id)+" · "+message);
            });
        }
        restore();
        connect(&timer,&QTimer::timeout,this,[this]{ tick(QDateTime::currentDateTime()); });
        timer.start(1000);
    }

    const QList<Rule> &items() const { return rules; }
    bool add(Rule r) {
        if (rules.size()>=64 || !r.valid(nodes.keys())) return false;
        r.enabled = false;
        rules.append(r);
        save();
        return true;
    }
    bool replaceDisabled(int i,Rule r) {
        if (i<0 || i>=rules.size() || rules.at(i).enabled ||
            !r.valid(nodes.keys()) || !canEnable(rules,r,i)) return false;
        r.enabled=false;
        r.lastRun=QDate();
        rules[i]=r;
        save();
        return true;
    }
    bool toggle(int i) {
        if (i<0 || i>=rules.size()) return false;
        auto &r=rules[i];
        if (!r.enabled && (!r.valid(nodes.keys()) || !canEnable(rules,r,i))) return false;
        r.enabled=!r.enabled;
        save();
        return true;
    }
    void remove(int i) {
        if (i<0 || i>=rules.size()) return;
        rules.removeAt(i);
        save();
    }
    void tick(const QDateTime &now) {
        for (auto &r : rules) {
            if (!r.due(now)) continue;
            r.lastRun=now.date();
            save();
            dispatch(r);
        }
    }
private:
    void dispatch(const Rule &r) {
        const auto text = r.summary();
        auto *source=nodes.value(r.source);
        if (!r.source.isEmpty() && (!source || !source->online() || source->powered()!=r.whenOn)) {
            report(text+" · 条件未满足");
            return;
        }
        for (const auto &c:r.additionalConditions) {
            auto *guard=nodes.value(c.source);
            if (!guard || !guard->online() || guard->powered()!=c.whenOn) {
                report(text+" · 条件未满足："+QString::fromLatin1(c.source));
                return;
            }
        }
        // Each output is independent: failure or no-op at one target does not
        // suppress the others. Device owns the individual request/ack deadline.
        for (const auto &a:r.actions()) {
            auto *target=nodes.value(a.target);
            const auto detail=text+" · "+QString::fromLatin1(a.target);
            if (!target || !target->available()) {
                report(detail+" · 目标离线、忙碌或只读，跳过");
            } else if (target->powered()==a.turnOn) {
                report(detail+" · 已是目标状态");
            } else {
                pending[a.target]=detail;
                report(detail+" · 等待回执");
                target->request(a.turnOn);
            }
        }
    }
    void save() {
        QVariantList rows;
        for (const auto &r : rules) {
            QString kind=r.scheduled()?"daily":"edge";
            QVariantMap row{{"kind",kind},{"time",r.time},{"source",r.source},
                {"whenOn",r.whenOn},{"target",r.target},{"turnOn",r.turnOn},
                {"enabled",r.enabled},{"last",r.lastRun}};
            if (!r.additionalActions.isEmpty()) {
                // Old versions ignore unknown kinds instead of executing only
                // the first output of a multi-action rule.
                row["kind"]=kind+"_multi";
                QVariantList actions;
                for (const auto &a:r.additionalActions)
                    actions.append(QVariantMap{{"target",a.target},{"turnOn",a.turnOn}});
                row["additionalActions"]=actions;
            }
            if (!r.additionalConditions.isEmpty()) {
                row["kind"]=row.value("kind").toString()+"_guarded";
                QVariantList conditions;
                for (const auto &c:r.additionalConditions)
                    conditions.append(QVariantMap{{"source",c.source},{"whenOn",c.whenOn}});
                row["additionalConditions"]=conditions;
            }
            rows.append(row);
        }
        QSettings settings;
        settings.setValue(key,rows);
        settings.sync();
        if (settings.status()!=QSettings::NoError) report("规则存储失败，请检查配置目录");
    }
    void restore() {
        const auto rows=QSettings().value(key).toList();
        for (const auto &row : rows) {
            if (rules.size()>=64) break;
            const auto m=row.toMap();
            Rule r{m.value("time").toTime(),m.value("source").toByteArray(),
                m.value("whenOn").toBool(),m.value("target").toByteArray(),
                m.value("turnOn").toBool(),m.value("enabled").toBool(),m.value("last").toDate()};
            const QString kind=r.scheduled()?"daily":"edge";
            const auto storedKind=m.value("kind").toString();
            const bool multi=storedKind==kind+"_multi" || storedKind==kind+"_multi_guarded";
            const bool guarded=storedKind==kind+"_guarded" || storedKind==kind+"_multi_guarded";
            if ((storedKind!=kind && !multi && !guarded) ||
                !m.contains("turnOn") || !m.contains("whenOn") || !m.contains("source")) continue;
            if (multi) {
                const auto actions=m.value("additionalActions").toList();
                if (actions.isEmpty() || actions.size()>=Rule::MaxActions) continue;
                bool malformed=false;
                for (const auto &entry:actions) {
                    const auto a=entry.toMap();
                    if (a.size()!=2 || !a.contains("target") ||
                        a.value("turnOn").type()!=QVariant::Bool ||
                        !Device::validId(a.value("target").toByteArray())) {
                        malformed=true;
                        break;
                    }
                    r.additionalActions.append({a.value("target").toByteArray(),a.value("turnOn").toBool()});
                }
                if (malformed) continue;
            } else if (m.contains("additionalActions")) continue;
            if (guarded) {
                const auto conditions=m.value("additionalConditions").toList();
                if (conditions.isEmpty() || conditions.size()>Rule::MaxAdditionalConditions) continue;
                bool malformed=false;
                for (const auto &entry:conditions) {
                    const auto c=entry.toMap();
                    if (c.size()!=2 || !c.contains("source") ||
                        c.value("whenOn").type()!=QVariant::Bool ||
                        !Device::validId(c.value("source").toByteArray())) {
                        malformed=true;
                        break;
                    }
                    r.additionalConditions.append({c.value("source").toByteArray(),c.value("whenOn").toBool()});
                }
                if (malformed) continue;
            } else if (m.contains("additionalConditions")) continue;
            if (!r.valid(nodes.keys()) || !canEnable(rules,r)) r.enabled=false;
            rules.append(r);
        }
    }
    const QString key;
    Report report;
    QTimer timer;
    QList<Rule> rules;
    QMap<QByteArray, Device *> nodes;
    QMap<QByteArray,bool> previous;
    QMap<QByteArray,QString> pending;
};
}
