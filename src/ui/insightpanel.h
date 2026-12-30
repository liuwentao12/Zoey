#pragma once

#include "ai/aiclient.h"
#include "core/anomaly.h"
#include <QCheckBox>
#include <QDateTime>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QQueue>
#include <QSettings>
#include <QVariant>
#include <QThread>
#include <QVBoxLayout>
#include <functional>

namespace zoey::ui {

// Model output is confined to advisory text; the deterministic monitor owns
// event and recovery status. No device tools or model chat history are shared.
class InsightPanel : public QWidget {
public:
    InsightPanel(const ModelConfig &config,std::function<bool()> idle,
                 std::function<void(int)> badge,QWidget *parent=nullptr)
        : QWidget(parent),config(config),idle(std::move(idle)),badge(std::move(badge)),
          detector(QThread::idealThreadCount())
    {
        auto *layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        auto *row=new QHBoxLayout;
        status=new QLabel("主动感知 · 等待采样");
        status->setObjectName("insightStatus");
        status->setTextFormat(Qt::PlainText);
        automatic=new QCheckBox("空闲时本地 AI 分析");
        automatic->setObjectName("insightAutoAnalysis");
        automatic->setChecked(QSettings().value("insights/autoAnalysis",true).toBool());
        row->addWidget(status,1);
        row->addWidget(automatic);
        layout->addLayout(row);
        events=new QListWidget;
        events->setObjectName("insightEvents");
        events->setWordWrap(true);
        events->setMinimumHeight(88);
        events->setMaximumHeight(170);
        layout->addWidget(events);
        client=new AiClient(config,this);
        connect(client,&AiClient::replyReceived,this,[this](QString text) {
            complete("本地 AI 建议："+text.simplified().left(180));
        });
        connect(client,&AiClient::errorOccurred,this,[this](QString) {
            complete("本地 AI 分析失败（监控记录仍有效）");
        });
        connect(automatic,&QCheckBox::toggled,this,[this](bool enabled){
            QSettings().setValue("insights/autoAnalysis",enabled);
            analyzeIfReady();
        });
        refreshStatus();
    }

    void observe(const Telemetry &sample) {
        for (const auto &e:detector.observe(sample)) {
            QString key,name,unit;
            switch (e.metric) {
                case AnomalyMetric::Memory: key="memory"; name="内存使用率"; unit="%"; break;
                case AnomalyMetric::Disk: key="disk"; name="磁盘使用率"; unit="%"; break;
                case AnomalyMetric::Load: key="load"; name="1 分钟系统负载"; break;
            }
            const auto value=QString::number(e.value,'f',1)+unit;
            const auto threshold=QString::number(e.threshold,'f',1)+unit;
            const auto evidence=name+" "+value+"，连续 3 次采样"+
                (e.raised ? "达到告警线 " : "降至恢复线 ")+threshold;
            if (e.raised) raise(key,evidence);
            else recover(key,evidence);
        }
        analyzeIfReady();
    }

    void observeDevice(const QString &id,bool online) {
        // First observation (including disconnected/unconfigured) establishes
        // no alarm. Only a previously observed online device can go offline.
        const auto key="device:"+id;
        if (online) {
            if (active.contains(key)) recover(key,"设备 "+id+" 已恢复在线");
            seenOnline.insert(id,true);
        } else if (seenOnline.value(id,false) && !active.contains(key)) {
            raise(key,"设备 "+id+" 从在线变为离线（网关未收到有效状态或连接断开）");
        }
        analyzeIfReady();
    }

    void analyzeIfReady() {
        while (!pending.isEmpty() && (active.value(pending.head().key,0)!=pending.head().id ||
                                      !find(pending.head().id))) pending.dequeue();
        refreshStatus();
        if (!automatic->isChecked() || inflight || pending.isEmpty() || !idle() ||
            !config.runtime->managed || !config.runtime->ready ||
            config.runtime->benchmarking || config.runtime->requests>0) return;
        const auto event=pending.dequeue();
        inflight=event.id;
        refreshStatus();
        client->sendMessage({{ChatMessage::Role::User,
            "你是本地网关的只读诊断助手。以下是网关实际观察的事件。"
            "用中文简短说明观察与一项排查建议，不推断根因或硬件安全阈值，不给出执行结论，不控制设备。\n"+
            event.evidence}});
    }

private:
    struct Pending { quint64 id; QString key,evidence; };
    quint64 append(const QString &message) {
        const auto id=++sequence;
        auto *item=new QListWidgetItem(QDateTime::currentDateTime().toString("HH:mm:ss")+"  "+message);
        item->setData(Qt::UserRole,QVariant::fromValue(id));
        events->insertItem(0,item);
        while (events->count()>30) {
            int oldest=events->count()-1;
            const auto protectedIds=active.values();
            while (oldest>0 && protectedIds.contains(events->item(oldest)->data(Qt::UserRole).toULongLong())) --oldest;
            delete events->takeItem(oldest);
        }
        return id;
    }
    QListWidgetItem *find(quint64 id) const {
        for (int i=0;i<events->count();++i)
            if (events->item(i)->data(Qt::UserRole).toULongLong()==id) return events->item(i);
        return nullptr;
    }
    void raise(const QString &key,const QString &evidence) {
        const auto id=append("异常 · "+evidence);
        active[key]=id;
        if (pending.size()>=30) pending.dequeue();
        pending.enqueue({id,key,evidence});
        refreshStatus();
    }
    void recover(const QString &key,const QString &evidence) {
        active.remove(key);
        append("恢复 · "+evidence);
        refreshStatus();
    }
    void refreshStatus() {
        badge(active.size());
        QString detail;
        if (inflight) detail=" · AI 分析中";
        else if (!automatic->isChecked()) detail=" · AI 已暂停";
        else if (!pending.isEmpty()) detail=" · 待空闲模型";
        else detail=" · 监控中";
        status->setText(QString("主动感知 · %1 项活动异常").arg(active.size())+detail);
    }
    void complete(const QString &text) {
        if (auto *item=find(inflight)) item->setText(item->text()+"\n"+text+"（针对触发时的观察）");
        inflight=0;
        refreshStatus();
    }

    const ModelConfig config;
    const std::function<bool()> idle;
    const std::function<void(int)> badge;
    AnomalyDetector detector;
    QLabel *status=nullptr;
    QCheckBox *automatic=nullptr;
    QListWidget *events=nullptr;
    AiClient *client=nullptr;
    QHash<QString,quint64> active;
    QHash<QString,bool> seenOnline;
    QQueue<Pending> pending;
    quint64 sequence=0,inflight=0;
};
}
