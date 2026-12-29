#pragma once
#include "devices/lamp.h"
#include "ai/aiclient.h"
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace zoey::ui {
// Only a validated action can reach the device. Chat text never becomes an MQTT payload.
inline QWidget *lampView(Lamp *lamp)
{
    auto *page=new QWidget;
    auto *layout=new QVBoxLayout(page);
    layout->setSpacing(14);
    auto *title=new QLabel("设备中心");
    title->setObjectName("hero");
    layout->addWidget(title);
    layout->addWidget(new QLabel(qEnvironmentVariableIsSet("ZOEY_SIMULATED")
        ? "虚拟台灯   /   本机模拟" : "台灯   /   MQTT 节点"));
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
    auto *on=new QPushButton("打开台灯");
    auto *off=new QPushButton("关闭台灯");
    on->setObjectName("lampOn");
    off->setObjectName("lampOff");
    row->addWidget(on);
    row->addWidget(off);
    box->addWidget(state);
    box->addWidget(receipt);
    box->addLayout(row);
    layout->addWidget(card);
    auto *intent=new QLineEdit;
    intent->setPlaceholderText("让本地模型理解指令，例如「帮我把台灯熄掉」");
    auto *parse=new QPushButton("解析指令");
    parse->setObjectName("chip");
    auto *ask=new QHBoxLayout;
    ask->addWidget(intent,1);
    ask->addWidget(parse);
    layout->addLayout(ask);
    auto *note=new QLabel("模型只提出开关建议，确认后才执行。可在聊天框直接输入「打开台灯」「关闭台灯」「台灯状态」。");
    note->setWordWrap(true);
    note->setObjectName("small");
    layout->addWidget(note);
    layout->addStretch();
    const auto update=[=] {
        state->setText(lamp->description());
        on->setEnabled(lamp->available() && !lamp->powered());
        off->setEnabled(lamp->available() && lamp->powered());
        parse->setEnabled(lamp->available() && intent->isEnabled() && !intent->text().trimmed().isEmpty());
    };
    QObject::connect(lamp,&Lamp::changed,page,update);
    QObject::connect(intent,&QLineEdit::textChanged,page,update);
    QObject::connect(lamp,&Lamp::result,page,[=](bool,const QString &message) {
        receipt->setText(message);
    });
    QObject::connect(on,&QPushButton::clicked,page,[=]{ lamp->request(true); });
    QObject::connect(off,&QPushButton::clicked,page,[=]{ lamp->request(false); });
    auto *ai=new AiClient(ModelConfig{},page);
    QObject::connect(intent,&QLineEdit::returnPressed,parse,&QPushButton::click);
    QObject::connect(parse,&QPushButton::clicked,page,[=] {
        intent->setEnabled(false);
        update();
        receipt->setText("正在本地解析…");
        ai->sendMessage({{ChatMessage::Role::User,
            QStringLiteral("仅分类以下单条台灯指令。明确打开输出 ON，明确关闭输出 OFF。否定、疑问、条件、复合或不明输出 NONE。只输出一个英文词。指令：")+intent->text()}});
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
        if (QMessageBox::question(page,"确认台灯操作",target?"打开台灯？":"关闭台灯？",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) {
            receipt->setText("已确认操作");
            lamp->request(target);
        } else receipt->setText("已取消");
    });
    update();
    return page;
}
}
