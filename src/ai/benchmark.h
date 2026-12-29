#pragma once
#include <QElapsedTimer>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace zoey::benchmark {
// Linux reports RSS in KiB. Include router workers, without counting a PID twice.
inline qint64 rss(qint64 pid)
{
    if (pid <= 0) return 0;
    QSet<qint64> seen;
    QList<qint64> todo{pid};
    qint64 total = 0;
    while (!todo.isEmpty() && seen.size() < 64) {
        const auto next = todo.takeLast();
        if (seen.contains(next) || next <= 0) continue;
        seen.insert(next);
        const auto base = QString("/proc/%1/").arg(next);
        QFile status(base+"status");
        if (!status.open(QIODevice::ReadOnly)) continue;
        for (const auto &line : status.readAll().split('\n'))
            if (line.startsWith("VmRSS:")) total += line.simplified().split(' ').value(1).toLongLong();
        const QDir tasks(base + "task");
        for (const auto &tid : tasks.entryList(QDir::Dirs|QDir::NoDotAndDotDot)) {
            QFile children(tasks.filePath(tid + "/children"));
            if (children.open(QIODevice::ReadOnly))
                for (const auto &id : children.readAll().split(' ')) todo.append(id.toLongLong());
        }
    }
    return total;
}

struct Sample {
    QByteArray pending;
    qint64 first = -1, peak = 0;
    double rate = 0;
    bool done = false, malformed = false;
    QElapsedTimer clock;
    void feed(const QByteArray &data, qint64 elapsed) {
        pending += data;
        int end;
        while ((end=pending.indexOf('\n')) >= 0) {
            const auto line = pending.left(end).trimmed();
            pending.remove(0,end+1);
            if (!line.startsWith("data:")) continue;
            auto raw = line.mid(5).trimmed();
            if (raw == "[DONE]") { done = true; continue; }
            const auto event = QJsonDocument::fromJson(raw).object();
            if (event.isEmpty() || event.contains("error")) { malformed = true; continue; }
            if (first < 0 && !event.value("content").toString().isEmpty()) first=elapsed;
            const auto timing = event.value("timings").toObject();
            if (timing.contains("predicted_per_second"))
                rate = timing.value("predicted_per_second").toDouble();
            if (event.value("stop").toBool()) done=true;
        }
    }
};
}
