#pragma once

#include "telemetry.h"
#include <QDateTime>
#include <QList>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace zoey::insight {

struct Record {
    QDateTime stamp;
    QString evidence;
    bool historical=false;
};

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
    return lines.join("\n");
}
}
