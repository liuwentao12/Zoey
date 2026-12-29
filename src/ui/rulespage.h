#pragma once
#include "devices/automation.h"
#include <QComboBox>
#include <QLabel>
#include <QMessageBox>
#include <QTimeEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <QFormLayout>

namespace zoey::ui {
inline QWidget *rulesPage(const QList<Device *> &nodes, bool showcase=false)
{
    auto *page = new QWidget;
    auto *box = new QVBoxLayout(page);
    auto *hint = new QLabel("规则仅在 Zoey 运行时执行。启用后会自动发送指令，无需逐次确认。");
    hint->setWordWrap(true);
    box->addWidget(hint);
    auto *form = new QFormLayout;
    auto *kind = new QComboBox;
    kind->addItems({"每天定时","设备状态变化"});
    auto *time = new QTimeEdit(QTime(8,0));
    time->setDisplayFormat("HH:mm");
    auto *source = new QComboBox;
    auto *state = new QComboBox;
    auto *target = new QComboBox;
    auto *action = new QComboBox;
    source->addItem("无条件",QByteArray());
    for (auto *node : nodes) {
        source->addItem(QString::fromLatin1(node->id()),node->id());
        target->addItem(QString::fromLatin1(node->id()),node->id());
    }
    state->addItems({"开启","关闭"});
    action->addItems({"打开","关闭"});
    auto pair = [](QWidget *a, QWidget *b) {
        auto *line = new QHBoxLayout;
        line->addWidget(a,1);
        line->addWidget(b,1);
        return line;
    };
    form->addRow("触发方式",pair(kind,time));
    form->addRow("条件设备与状态",pair(source,state));
    form->addRow("目标设备与动作",pair(target,action));
    box->addLayout(form);
    auto *create = new QPushButton("添加规则（默认停用）");
    box->addWidget(create);
    auto *rules = new QComboBox;
    auto *toggle = new QPushButton("启用 / 停用");
    auto *remove = new QPushButton("删除规则");
    auto *row = new QHBoxLayout;
    row->addWidget(rules,1);
    row->addWidget(toggle);
    row->addWidget(remove);
    box->addLayout(row);
    auto *log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(100);
    log->setPlaceholderText("触发记录与设备回执");
    box->addWidget(log);
    const auto report = [log](const QString &s) {
        log->appendPlainText(QTime::currentTime().toString("HH:mm:ss")+"  "+s);
    };
    const auto broker = qEnvironmentVariable("ZOEY_MQTT_HOST","127.0.0.1")+":"+
        qEnvironmentVariable("ZOEY_MQTT_PORT","1883");
    const auto scope = qEnvironmentVariableIsSet("ZOEY_SIMULATED") ?
        QString("simulation") : QString::fromLatin1(broker.toUtf8().toHex());
    if (qEnvironmentVariableIsSet("ZOEY_SIMULATED"))
        hint->setText("模拟环境 · 规则仅控制虚拟节点，启用后自动执行。");
    auto *engine = new Automation(nodes,showcase ? QString() : "rules/v1/"+scope,report,page);
    if (showcase) {
        hint->setText("演示规则只在本次运行生效。alpha 的开关状态会同步至 beta。");
        for (bool value : {true,false}) {
            engine->add({QTime(),"alpha",value,"beta",value,false,{}});
            engine->toggle(engine->items().size()-1);
        }
    }
    const auto render = [=](int index) {
        rules->clear();
        for (const auto &r : engine->items())
            rules->addItem((r.enabled ? "已启用 · " : "停用 · ") + r.summary());
        rules->setCurrentIndex(qMin(index,rules->count()-1));
        toggle->setEnabled(rules->count()>0);
        remove->setEnabled(rules->count()>0);
    };
    render(0);
    const auto sync = [=] {
        const bool daily = kind->currentIndex()==0;
        time->setEnabled(daily);
        state->setEnabled(source->currentIndex()>0);
        create->setEnabled(!nodes.isEmpty() && (daily || (source->currentIndex()>0 &&
            source->currentData()!=target->currentData())));
    };
    for (auto *c : {kind,source,target})
        QObject::connect(c,QOverload<int>::of(&QComboBox::currentIndexChanged),page,sync);
    sync();
    QObject::connect(create,&QPushButton::clicked,page,[=] {
        Rule r;
        if (kind->currentIndex()==0) r.time=time->time();
        r.source=source->currentData().toByteArray();
        r.whenOn=state->currentIndex()==0;
        r.target=target->currentData().toByteArray();
        r.turnOn=action->currentIndex()==0;
        if (engine->add(r)) render(engine->items().size()-1);
        else report("请检查设备选择和规则数量（最多 64 条）");
    });
    QObject::connect(toggle,&QPushButton::clicked,page,[=] {
        const int i=rules->currentIndex();
        if (i<0) return;
        const auto r=engine->items().at(i);
        if (!r.enabled && QMessageBox::question(page,"启用自动控制",
                r.summary()+(showcase ? "\n确认在本次演示中启用？" : "\n启用后自动执行，重启后仍生效。确认启用？"),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        if (!engine->toggle(i)) report("无法启用，请检查设备是否存在、规则冲突或循环联动。");
        render(i);
    });
    QObject::connect(remove,&QPushButton::clicked,page,[=] {
        const int i=rules->currentIndex();
        if (i>=0 && QMessageBox::question(page,"删除规则",rules->currentText()+"？",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) {
            engine->remove(i);
            render(i);
        }
    });
    return page;
}
}
