#pragma once
#include "devices/device.h"
#include "ai/aiclient.h"
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace zoey::ui {
// Only a validated action can reach the device. Chat text never becomes an MQTT payload.
inline QWidget *deviceView(Device *device)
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
    intent->setPlaceholderText("让本地模型理解指令，例如「帮我关闭设备」");
    auto *parse=new QPushButton("解析指令");
    parse->setObjectName("chip");
    auto *ask=new QHBoxLayout;
    ask->addWidget(intent,1);
    ask->addWidget(parse);
    layout->addLayout(ask);
    auto *note=new QLabel("模型建议需确认。聊天口令为「打开设备 ID」「关闭设备 ID」「设备状态 ID」，单节点可省略 ID。");
    note->setWordWrap(true);
    note->setObjectName("small");
    layout->addWidget(note);
    layout->addStretch();
    const auto update=[=] {
        state->setText(device->description());
        on->setEnabled(device->available() && !device->powered());
        off->setEnabled(device->available() && device->powered());
        parse->setEnabled(device->available() && intent->isEnabled() && !intent->text().trimmed().isEmpty());
    };
    QObject::connect(device,&Device::changed,page,update);
    QObject::connect(intent,&QLineEdit::textChanged,page,update);
    QObject::connect(device,&Device::result,page,[=](bool,const QString &message) {
        receipt->setText(message);
    });
    QObject::connect(on,&QPushButton::clicked,page,[=]{ device->request(true); });
    QObject::connect(off,&QPushButton::clicked,page,[=]{ device->request(false); });
    auto *ai=new AiClient(ModelConfig{},page);
    QObject::connect(intent,&QLineEdit::returnPressed,parse,&QPushButton::click);
    QObject::connect(parse,&QPushButton::clicked,page,[=] {
        intent->setEnabled(false);
        update();
        receipt->setText("正在本地解析…");
        ai->sendMessage({{ChatMessage::Role::User,
            QStringLiteral("仅分类以下单条设备指令。明确打开输出 ON，明确关闭输出 OFF。否定、疑问、条件、复合或不明输出 NONE。只输出一个英文词。指令：")+intent->text()}});
    });
    QObject::connect(ai,&AiClient::errorOccurred,page,[=](const QString &message) {
        intent->setEnabled(true);
        receipt->setText("解析失败，未执行。"+message);
        update();
    });
    QObject::connect(ai,&AiClient::replyReceived,page,[=](const QString &answer) {
        const QString action=answer.trimmed();
        intent->setEnabled(true);
        update();
        if (action!="ON" && action!="OFF") {
            receipt->setText("没有识别出单一开关指令，未执行。");
            return;
        }
        const bool target=action=="ON";
        if (QMessageBox::question(page,"确认设备操作",QString(target ? "打开设备 %1？" : "关闭设备 %1？").arg(QString::fromLatin1(device->id())),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) {
            receipt->setText("已确认操作");
            device->request(target);
        } else receipt->setText("已取消");
    });
    update();
    return page;
}
}
