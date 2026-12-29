#pragma once
#include "ai/benchmark.h"
#include "ai/modelservice.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTableWidget>
#include <QHeaderView>
#include <QDateTime>
#include <QTimer>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>

namespace zoey::ui {
inline void benchmarkView(QVBoxLayout *box, ModelService *service)
{
    auto *page = box->parentWidget();
    auto *line = new QHBoxLayout;
    auto *start = new QPushButton("运行固定提示词测速");
    auto *meter = new QLabel;
    line->addWidget(start);
    line->addWidget(meter,1);
    box->addLayout(line);
    auto *status = new QLabel("每次最多生成 64 tokens，历史保存最近 30 次成功测量。");
    status->setWordWrap(true);
    box->addWidget(status);
    auto *table = new QTableWidget(0,6);
    table->setHorizontalHeaderLabels({"模型","首段 ms","tokens/s","峰值 MiB","上下文 / 线程","测试时间"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->setMinimumHeight(175);
    box->addWidget(table);
    const auto render = [=] {
        const auto rows = QSettings().value("bench/rows").toList();
        table->setRowCount(rows.size());
        for (int row=0; row<rows.size(); ++row) {
            const auto values = rows.at(row).toStringList();
            for (int col=0; col<6; ++col) table->setItem(row,col,new QTableWidgetItem(values.value(col)));
        }
    };
    render();
    auto *net = new QNetworkAccessManager(page);
    auto *timer = new QTimer(page);
    const auto rt = service->config().runtime;
    const auto update = [=] {
        start->setEnabled(rt->ready && rt->requests==0);
        const auto kb = benchmark::rss(service->pid());
        meter->setText(kb ? QString("服务 RSS · %1 MiB").arg(kb/1024) : "服务 RSS · —");
    };
    QObject::connect(timer,&QTimer::timeout,page,update);
    timer->start(1000);
    update();
    QObject::connect(start,&QPushButton::clicked,page,[=] {
        if (!rt->ready || rt->requests) return;
        ++rt->requests;
        rt->benchmarking = true;
        update();
        status->setText("正在测速…");
        QNetworkRequest req(service->config().endpoint("/completion"));
        req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
        req.setTransferTimeout(180000);
        const QJsonObject body{{"model",rt->id},{"prompt","Explain how a temperature sensor works in five sentences."},
            {"stream",true},{"temperature",0},{"n_predict",64},{"cache_prompt",false}};
        auto sample = std::make_shared<benchmark::Sample>();
        sample->peak = benchmark::rss(service->pid());
        sample->clock.start();
        auto *reply = net->post(req,QJsonDocument(body).toJson(QJsonDocument::Compact));
        auto *poll = new QTimer(reply);
        QObject::connect(poll,&QTimer::timeout,page,[=] {
            sample->peak = qMax(sample->peak,benchmark::rss(service->pid()));
        });
        poll->start(250);
        QObject::connect(reply,&QNetworkReply::readyRead,page,[=] {
            sample->feed(reply->readAll(),sample->clock.elapsed());
        });
        QObject::connect(reply,&QNetworkReply::finished,page,[=] {
            reply->deleteLater();
            --rt->requests;
            rt->benchmarking = false;
            update();
            sample->feed(reply->readAll()+"\n",sample->clock.elapsed());
            if (reply->error() || sample->malformed || !sample->done || sample->first<0 || sample->rate<=0) {
                status->setText("未记录。请检查服务是否支持 /completion 流式输出和 timings。");
                return;
            }
            QStringList row{rt->id,QString::number(sample->first),QString::number(sample->rate,'f',2),
                sample->peak ? QString::number(sample->peak/1024) : QString("—"),
                QString("%1 / %2").arg(rt->profile.context).arg(rt->profile.threads),
                QDateTime::currentDateTime().toString("MM-dd hh:mm:ss")};
            QSettings s;
            auto rows = s.value("bench/rows").toList();
            rows.prepend(QVariant(row));
            while (rows.size()>30) rows.removeLast();
            s.setValue("bench/rows",rows);
            render();
            status->setText("测速完成。首段延迟包含本地 HTTP 和提示词处理时间。");
        });
    });
}
}
