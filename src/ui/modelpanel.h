#pragma once
#include "ai/modelservice.h"
#include "downloads.h"
#include "benchmarkview.h"
#include "toolcheck.h"
#include <QComboBox>
#include <QTimer>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QFormLayout>
#include <QPushButton>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QScrollArea>

namespace zoey::ui {
inline QWidget *modelPanel(ModelService *service,QComboBox *selector)
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    scroll->setWidget(page);
    auto *box = new QVBoxLayout(page);
    const QString folder = service->config().folder;
    QDir().mkpath(folder);
    auto *title = new QLabel("本地模型  ·  " + folder);
    title->setWordWrap(true);
    box->addWidget(title);
    auto *row = new QHBoxLayout;
    auto *files = new QComboBox;
    auto *refresh = new QPushButton("重新扫描");
    auto *apply = new QPushButton("保存并加载");
    auto *stop = new QPushButton("卸载");
    row->addWidget(files,1);
    for (auto *b : {refresh,apply,stop}) row->addWidget(b);
    box->addLayout(row);
    auto *info = new QLabel;
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    box->addWidget(info);
    auto *form = new QFormLayout;
    auto spin = [=](QString name,int lo,int hi) {
        auto *value = new QSpinBox;
        value->setRange(lo,hi);
        form->addRow(name,value);
        return value;
    };
    auto *context = spin("上下文长度",2048,65536);
    auto *threads = spin("推理线程",1,64);
    auto *tokens = spin("最大输出 tokens",16,32768);
    auto *temp = new QDoubleSpinBox;
    temp->setRange(0,2);
    temp->setSingleStep(0.1);
    form->addRow("Temperature",temp);
    auto *thinking = new QCheckBox("启用思考（需要模板支持）");
    auto *tools = new QCheckBox("启用设备工具");
    form->addRow(thinking,tools);
    box->addLayout(form);
    box->addWidget(new ToolCheck(service->config(),page));
    const auto populate = [=] {
        const auto p = ModelConfig::profile(files->currentData().toString());
        context->setValue(p.context);
        threads->setValue(p.threads);
        tokens->setMaximum(p.context/2);
        tokens->setValue(p.tokens);
        temp->setValue(p.temperature);
        thinking->setChecked(p.thinking);
        tools->setChecked(p.tools);
    };
    QObject::connect(context,QOverload<int>::of(&QSpinBox::valueChanged),page,[=](int n){ tokens->setMaximum(n/2); });
    QObject::connect(files,QOverload<int>::of(&QComboBox::currentIndexChanged),page,populate);
    const auto scan = [=] {
        const auto names = service->config().files();
        for (auto *combo : {selector,files}) {
            QSignalBlocker guard(combo);
            combo->clear();
            combo->addItem("默认 · Qwen3-4B",QString(""));
            for (const auto &name : names) combo->addItem(name,name);
            combo->setCurrentIndex(qMax(0,combo->findData(service->selected())));
        }
        populate();
    };
    const auto sync = [=] {
        const auto &rt = *service->config().runtime;
        const bool free = !service->isSwitching() && rt.requests==0;
        selector->setEnabled(free);
        apply->setEnabled(free);
        stop->setEnabled(rt.requests==0);
        selector->setCurrentIndex(rt.ready ? qMax(0,selector->findData(service->selected())) : -1);
        selector->setPlaceholderText(service->isSwitching() ? "正在加载…" : "未加载");
        info->setText(rt.ready ? "当前模型 · " + rt.id : "等待模型就绪，设备管理仍可用");
    };
    QObject::connect(refresh,&QPushButton::clicked,page,[=]{ scan(); sync(); });
    QObject::connect(selector,QOverload<int>::of(&QComboBox::activated),page,[=](int index) {
        files->setCurrentIndex(index);
        service->select(selector->itemData(index).toString());
        sync();
    });
    QObject::connect(apply,&QPushButton::clicked,page,[=] {
        const auto name = files->currentData().toString();
        QSettings s;
        s.beginGroup("profiles/" + (name.isEmpty() ? QString("default") : name));
        s.setValue("context",context->value());
        s.setValue("threads",threads->value());
        s.setValue("tokens",tokens->value());
        s.setValue("temperature",temp->value());
        s.setValue("thinking",thinking->isChecked());
        s.setValue("tools",tools->isChecked());
        s.sync();
        service->select(name);
    });
    QObject::connect(stop,&QPushButton::clicked,service,&ModelService::unload);
    QObject::connect(service,&ModelService::statusChanged,page,sync);
    auto *timer = new QTimer(page);
    QObject::connect(timer,&QTimer::timeout,page,sync);
    timer->start(500);
    scan();
    sync();
    downloads(box,service,files,[=]{ scan(); sync(); });
    benchmarkView(box,service);
    box->addStretch();
    return scroll;
}
}
