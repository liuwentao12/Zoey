#pragma once
#include "devices/device.h"
#include "ai/aiclient.h"
#include <QLabel>
#include <QVariant>
#include <QLineEdit>
#include "ai/devicetools.h"
#include <QPushButton>
#include <QVBoxLayout>

namespace zoey::ui {
// Only a validated action can reach the device. Chat text never becomes an MQTT payload.
inline QWidget *deviceView(Device *device, const ModelConfig &config = ModelConfig{})
{
    auto *page=new QWidget;
    auto *layout=new QVBoxLayout(page);
    layout->setSpacing(14);
    auto *title=new QLabel("设备中心");
    title->setObjectName("hero");
    layout->addWidget(title);
    layout->addWidget(new QLabel(qEnvironmentVariableIsSet("ZOEY_SIMULATED")
        ? "虚拟设备   /   本机模拟" : "设备   /   MQTT 节点"));
    if (Device::validId(device->id()))
        layout->addWidget(new QLabel("设备 ID · " + QString::fromLatin1(device->id())));
    auto *card=new QWidget;
    card->setObjectName("card");
    auto *box=new QVBoxLayout(card);
    box->setContentsMargins(20,20,20,20);
    auto *state=new QLabel;
    state->setObjectName("heading");
    auto *receipt=new QLabel("尚未发送命令");
    receipt->setTextFormat(Qt::PlainText);
    receipt->setWordWrap(true);
    receipt->setObjectName("small");
    receipt->setProperty("deviceReceipt",true);
    auto *row=new QHBoxLayout;
    auto *on=new QPushButton("打开设备");
    auto *off=new QPushButton("关闭设备");
    on->setObjectName("deviceOn");
    off->setObjectName("deviceOff");
    row->addWidget(on);
    row->addWidget(off);
    box->addWidget(state);
    box->addWidget(receipt);
    box->addLayout(row);
    layout->addWidget(card);
    auto *intent=new QLineEdit;
    intent->setObjectName("deviceIntent");
    intent->setMaxLength(512);
    intent->setPlaceholderText("查询当前状态，或提出一个开关操作");
    auto *parse=new QPushButton("调用工具");
    parse->setObjectName("chip");
    auto *ask=new QHBoxLayout;
    ask->addWidget(intent,1);
    ask->addWidget(parse);
    layout->addLayout(ask);
    auto *confirm = new QPushButton;
    confirm->setObjectName("confirmPower");
    auto *cancel = new QPushButton("取消");
    cancel->setObjectName("cancelPower");
    auto *actions = new QHBoxLayout;
    actions->addWidget(confirm);
    actions->addWidget(cancel);
    layout->addLayout(actions);
    auto *expiry = new QTimer(page);
    expiry->setSingleShot(true);
    expiry->setTimerType(Qt::PreciseTimer);
    const auto showProposal = [=](bool visible) {
        confirm->setVisible(visible);
        cancel->setVisible(visible);
        if (visible) expiry->start(30000);
        else expiry->stop();
        intent->setEnabled(!visible);
    };
    showProposal(false);
    auto *note=new QLabel("模型建议需确认。聊天口令为「打开设备 ID」「关闭设备 ID」「设备状态 ID」，单节点可省略 ID。");
    note->setWordWrap(true);
    note->setObjectName("small");
    layout->addWidget(note);
    layout->addStretch();
    const auto update=[=] {
        state->setText(device->description());
        on->setEnabled(device->available() && !device->powered());
        off->setEnabled(device->available() && device->powered());
        if (expiry->isActive() && (!device->available() ||
                device->powered() == confirm->property("target").toBool())) {
            showProposal(false);
            receipt->setText("设备状态或权限已改变，请重新请求。");
        }
        parse->setEnabled(intent->isEnabled() && !intent->text().trimmed().isEmpty());
    };
    QObject::connect(device,&Device::changed,page,update);
    QObject::connect(intent,&QLineEdit::textChanged,page,update);
    QObject::connect(device,&Device::result,page,[=](bool,const QString &message) {
        receipt->setText(message);
    });
    QObject::connect(on,&QPushButton::clicked,page,[=]{ device->request(true); });
    QObject::connect(off,&QPushButton::clicked,page,[=]{ device->request(false); });
    auto *ai = new AiClient(config,page);
    const auto id = QString::fromLatin1(device->id());
    QObject::connect(intent,&QLineEdit::returnPressed,parse,&QPushButton::click);
    QObject::connect(parse,&QPushButton::clicked,page,[=] {
        intent->setEnabled(false);
        update();
        receipt->setText("正在选择设备工具…");
        const bool writable = device->available();
        ai->setProperty("offeredPower", writable);
        ai->requestTool(QStringLiteral("当前唯一设备 ID 为 %1。查询时只读取状态，明确要求开关时才建议操作。"
            "其他设备、否定命令、条件或多个动作均不调用工具。").arg(id),
            intent->text().trimmed(), tools::definitions(id,writable));
    });
    const auto finish = [=](const QString &message) {
        showProposal(false);
        receipt->setText(message);
        update();
    };
    QObject::connect(ai,&AiClient::errorOccurred,page,[=](const QString &message) {
        finish("未执行。"+message);
    });
    QObject::connect(ai,&AiClient::toolRequested,page,[=](const QString &name,const QJsonObject &args) {
        const auto action = tools::validate(name,args,id,
            ai->property("offeredPower").toBool() && device->available());
        if (action == tools::Action::Read) {
            finish(id + " · " + device->description());
            return;
        }
        if (action == tools::Action::Invalid) {
            finish("工具、目标或参数无效，或当前不可控制。未执行。");
            return;
        }
        const bool target = action == tools::Action::On;
        if (device->powered() == target) {
            finish("已是目标状态，未发送命令。");
            return;
        }
        confirm->setProperty("target",target);
        confirm->setText(QString(target ? "确认打开 %1" : "确认关闭 %1").arg(id));
        receipt->setText("模型建议操作，30 秒内确认后才会发送。");
        showProposal(true);
    });
    QObject::connect(expiry,&QTimer::timeout,page,[=]{ finish("建议已过期，未执行。"); });
    QObject::connect(cancel,&QPushButton::clicked,page,[=]{ finish("已取消，未执行。"); });
    QObject::connect(confirm,&QPushButton::clicked,page,[=] {
        if (!expiry->isActive()) return;
        const bool target = confirm->property("target").toBool();
        if (!device->available() || device->powered() == target) {
            finish("设备已变化，未执行。");
            return;
        }
        finish("等待设备回执…");
        device->request(target);
    });
    update();
    return page;
}
}
