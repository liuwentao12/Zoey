#pragma once
#include "devices/device.h"
#include <QDateTime>
#include <QSettings>
#include <QSet>
#include <QMap>
#include <functional>

namespace zoey {
struct Rule {
    // Invalid time means an edge-triggered rule. A timed rule may also have a guard.
    QTime time;
    QByteArray source;
    bool whenOn = true;
    QByteArray target;
    bool turnOn = true;
    bool enabled = false;
    QDate lastRun;

    bool scheduled() const { return time.isValid(); }
    bool due(const QDateTime &now) const {
        return enabled && scheduled() && (!lastRun.isValid() || now.date()>lastRun) &&
            now.time().hour()==time.hour() && now.time().minute()==time.minute();
    }
    bool valid(const QList<QByteArray> &ids) const {
        return ids.contains(target) && (scheduled() || !source.isEmpty()) &&
            (source.isEmpty() || ids.contains(source)) && (scheduled() || source!=target);
    }
    QString summary() const {
        QString trigger = scheduled() ? "每天 "+time.toString("HH:mm") : "当";
        if (!source.isEmpty()) trigger += " " + QString::fromLatin1(source) +
            (whenOn ? " 开启" : " 关闭");
        return trigger + (turnOn ? " → 打开 " : " → 关闭 ") + QString::fromLatin1(target);
    }
};

inline bool canEnable(const QList<Rule> &rules, const Rule &next, int skip=-1)
{
    QSet<QByteArray> reached{next.target};
    for (int i=0;i<rules.size();++i) {
        const auto &r = rules.at(i);
        if (i==skip || !r.enabled) continue;
        if (r.target==next.target && (r.scheduled()==next.scheduled()) && (r.scheduled() ? r.time.toString("HH:mm")==next.time.toString("HH:mm") :
            (r.source==next.source && r.whenOn==next.whenOn))) return false;
    }
    if (next.scheduled()) return true;
    int size;
    do {
        size = reached.size();
        for (int i=0;i<rules.size();++i) {
            const auto &r=rules.at(i);
            if (i!=skip && r.enabled && !r.scheduled() && reached.contains(r.source))
                reached.insert(r.target);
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
        auto *target=nodes.value(r.target);
        if (!r.source.isEmpty() && (!source || !source->online() || source->powered()!=r.whenOn)) {
            report(text+" · 条件未满足");
        } else if (!target || !target->available()) {
            report(text+" · 目标离线、忙碌或只读，跳过");
        } else if (target->powered()==r.turnOn) {
            report(text+" · 已是目标状态");
        } else {
            pending[r.target]=text;
            report(text+" · 等待回执");
            target->request(r.turnOn);
        }
    }
    void save() {
        QVariantList rows;
        for (const auto &r : rules) rows.append(QVariantMap{
            {"kind",r.scheduled()?"daily":"edge"},{"time",r.time},{"source",r.source},
            {"whenOn",r.whenOn},{"target",r.target},{"turnOn",r.turnOn},
            {"enabled",r.enabled},{"last",r.lastRun}});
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
            if (m.value("kind").toString()!=(r.scheduled()?"daily":"edge") ||
                !m.contains("turnOn") || !m.contains("whenOn") || !m.contains("source")) continue;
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
