#pragma once

#include "telemetry.h"
#include <QDateTime>
#include <QList>
#include <QStringList>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace zoey::insight {

struct Record {
    QDateTime stamp;
    QString evidence;
    bool historical=false;
    QString source,episode,kind;
    qint64 durationMs=-1;
};

// Count distinct observed episodes, never recovery rows or unstructured legacy
// text. This is a retention-bounded lower bound, not a complete daily count.
inline QString recurrence(const Record &primary,QList<Record> rows)
{
    if (primary.kind!="raise" || primary.source.isEmpty() || primary.episode.isEmpty() ||
        !primary.stamp.isValid()) return {};
    std::stable_sort(rows.begin(),rows.end(),[](const Record &a,const Record &b){
        return a.stamp>b.stamp;
    });
    QSet<QString> seen{primary.episode};
    QStringList prior;
    for (const auto &r:rows) {
        if (r.kind!="raise" || r.source!=primary.source || r.episode.isEmpty() ||
            seen.contains(r.episode) || !r.stamp.isValid()) continue;
        const auto age=r.stamp.msecsTo(primary.stamp);
        if (age<0 || age>86400000) continue;
        seen.insert(r.episode);
        if (prior.size()<3) {
            auto line=QString(r.historical?"历史 · ":"本次 · ")+r.stamp.toUTC().toString(Qt::ISODate);
            if (r.durationMs>=0) line+=QString("，观察持续 %1 秒").arg(r.durationMs/1000.0,0,'f',1);
            else line+="，未记录恢复时长";
            prior.append(line);
        }
    }
    QString result=QString("所选触发前24小时内，保留记录中同来源异常 %1 次（含本次；最多30条历史，不代表完整统计）。").arg(seen.size());
    if (!prior.isEmpty()) result+="\n最近同源触发 UTC（最多3条）：\n"+prior.join("\n");
    return result;
}

// Deterministic, bounded observation snapshot. Temporal proximity is not
// causation; historical observations are explicitly separate from live state.
inline QString snapshot(const Record &primary,QList<Record> related,
                        const Telemetry &sample,const QDateTime &sampleTime,
                        const QDateTime &now)
{
    QStringList lines{
        "分析时刻 UTC："+now.toUTC().toString(Qt::ISODate),
        "触发证据 UTC："+primary.stamp.toUTC().toString(Qt::ISODate)+" "+primary.evidence.left(512)
    };
    const auto age=sampleTime.isValid()?sampleTime.msecsTo(now):-1;
    if (age<0 || age>10000) {
        lines.append("当前指标：采样过期或尚无有效采样，不用于分析。");
    } else {
        const auto metric=[](std::optional<double> value,double min,double max,const QString &unit) {
            return value && std::isfinite(*value) && *value>=min && *value<=max
                ? QString::number(*value,'f',1)+unit : QString("未知");
        };
        lines.append("当前指标（采样 UTC "+sampleTime.toUTC().toString(Qt::ISODate)+"）：内存 "+
            metric(sample.memoryPercent,0,100,"%")+"，磁盘 "+metric(sample.diskPercent,0,100,"%")+
            "，1分钟负载 "+metric(sample.load1,0,1e9,"")+"，温度 "+
            metric(sample.temperatureC,-100,1000,"°C"));
    }
    lines.append("触发前后5分钟内且分析时已观察到的相关记录（最多5条，仅时间关联，非因果）：");
    std::stable_sort(related.begin(),related.end(),[](const Record &a,const Record &b){
        return a.stamp>b.stamp;
    });
    int count=0;
    for (const auto &r:related) {
        if (!r.stamp.isValid() || r.stamp>now ||
            std::abs(primary.stamp.msecsTo(r.stamp))>300000 || r.evidence.isEmpty()) continue;
        lines.append(QString(r.historical?"历史 · ":"本次 · ")+r.stamp.toUTC().toString(Qt::ISODate)+
            " "+r.evidence.left(160));
        if (++count==5) break;
    }
    if (!count) lines.append("无符合时间窗口的其他记录。");
    const auto repeats=recurrence(primary,related);
    if (!repeats.isEmpty()) lines.append(repeats);
    return lines.join("\n");
}
}
