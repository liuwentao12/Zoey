#pragma once
#include "devices/automation.h"
#include "ai/aiclient.h"
#include "ai/ruletools.h"
#include "ai/ruledialog.h"
#include <QLineEdit>
#include <optional>
#include <memory>
#include <QComboBox>
#include <QLabel>
#include <QMessageBox>
#include <QTimeEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <QFormLayout>

namespace zoey::ui {
inline QWidget *rulesPage(const QList<Device *> &nodes, const ModelConfig &config = ModelConfig{})
{
    auto *page = new QWidget;
    auto *box = new QVBoxLayout(page);
    auto *hint = new QLabel("规则仅在 Zoey 运行时执行。启用后会自动发送指令，无需逐次确认。");
    hint->setWordWrap(true);
    box->addWidget(hint);
    auto *intent=new QLineEdit;
    intent->setObjectName("ruleIntent");
    intent->setMaxLength(512);
    intent->setPlaceholderText("描述每日定时或设备状态联动，写明设备 ID");
    auto *generate=new QPushButton("AI 生成规则");
    generate->setObjectName("generateRule");
    auto *ask=new QHBoxLayout;
    ask->addWidget(intent,1);
    ask->addWidget(generate);
    auto *resetDialog=new QPushButton("重新开始");
    resetDialog->setObjectName("resetRuleDialog");
    ask->addWidget(resetDialog);
    box->addLayout(ask);
    auto *preview=new QLabel("AI 只生成草稿，不会直接控制设备。");
    preview->setObjectName("ruleDraft");
    preview->setTextFormat(Qt::PlainText);
    preview->setWordWrap(true);
    box->addWidget(preview);
    auto *saveDraft=new QPushButton("确认添加草稿（停用）");
    saveDraft->setObjectName("saveRuleDraft");
    auto *cancelDraft=new QPushButton("取消草稿");
    cancelDraft->setObjectName("cancelRuleDraft");
    auto *draftActions=new QHBoxLayout;
    draftActions->addWidget(saveDraft);
    draftActions->addWidget(cancelDraft);
    box->addLayout(draftActions);
    saveDraft->hide();
    cancelDraft->hide();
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
    rules->setObjectName("ruleList");
    auto *toggle = new QPushButton("启用 / 停用");
    toggle->setObjectName("toggleRule");
    auto *remove = new QPushButton("删除规则");
    auto *row = new QHBoxLayout;
    row->addWidget(rules,1);
    row->addWidget(toggle);
    row->addWidget(remove);
    box->addLayout(row);
    auto *log = new QPlainTextEdit;
    log->setObjectName("ruleLog");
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
    auto *engine = new Automation(nodes,"rules/v1/"+scope,report,page);
    const auto render = [=](int index) {
        rules->clear();
        for (const auto &r : engine->items())
            rules->addItem((r.enabled ? "已启用 · " : "停用 · ") + r.summary());
        rules->setCurrentIndex(qMin(index,rules->count()-1));
        toggle->setEnabled(rules->count()>0);
        remove->setEnabled(rules->count()>0);
    };
    render(0);

    auto *ai=new AiClient(config,page);
    const auto offered=std::make_shared<ruletools::Catalog>();
    const auto draft=std::make_shared<std::optional<Rule>>();
    const auto dialog=std::make_shared<ruletools::Dialog>();
    const auto syncAI=[=] {
        const bool continuing=dialog->hasContext();
        generate->setText(continuing ? "回答并继续" : "AI 生成规则");
        intent->setPlaceholderText(continuing ? "直接回答上面的问题，无需重复规则" :
            "描述每日定时或设备状态联动，写明设备 ID");
        generate->setEnabled(intent->isEnabled() && !intent->text().trimmed().isEmpty() &&
            !ruletools::catalog(nodes).targets.isEmpty());
        resetDialog->setEnabled(intent->isEnabled() && continuing);
    };
    const auto finish=[=](const QString &message,bool reset=false) {
        draft->reset();
        if (reset) { dialog->reset(); intent->clear(); }
        else dialog->retry();
        intent->setEnabled(true);
        saveDraft->hide();
        cancelDraft->hide();
        preview->setText(message);
        syncAI();
    };
    const auto acceptable=[=](const Rule &r) {
        return ruletools::current(r,ruletools::catalog(nodes)) &&
            engine->items().size()<64 && canEnable(engine->items(),r);
    };
    for (auto *node : nodes) QObject::connect(node,&Device::changed,page,[=] {
        if (draft->has_value() && !acceptable(draft->value()))
            finish("设备能力已变化或规则冲突，请重新生成；未添加。");
        else syncAI();
    });
    QObject::connect(resetDialog,&QPushButton::clicked,page,[=]{
        finish("已开始新规则；此前意图和澄清内容已清除，未添加。",true);
    });
    QObject::connect(intent,&QLineEdit::textChanged,page,syncAI);
    QObject::connect(intent,&QLineEdit::returnPressed,generate,&QPushButton::click);
    QObject::connect(generate,&QPushButton::clicked,page,[=] {
        *offered=ruletools::catalog(nodes);
        if (offered->targets.isEmpty()) return;
        if (!dialog->begin(intent->text())) {
            finish("对话已达到长度限制，请缩短回答或重新开始。");
            return;
        }
        intent->setEnabled(false);
        syncAI();
        preview->setText("本地模型正在生成规则草稿…");
        ai->requestToolConversation(
            "仅提出一条自动化规则草稿，绝不直接执行。仅使用工具参数清单中登记的精确设备 ID。"
            "每天定时使用 daily_rule，状态变化使用 edge_rule；定时条件必须同时提供 source 和 when_on。"
            "若未明确指定设备 ID、开关状态或时间，或者有多条规则、一次性定时、非开关动作、"
            "复杂条件或任何不能确定的内容，必须调用 clarify_rule 追问。不要猜测，不要补充未请求的动作。"
            "连续对话时结合最初的用户意图和后续回答；之前助手的文字是澄清问题而不是执行结果。"
            "用户最新明确回答优先，每次仍须使用当前工具中的精确设备 ID。",
            dialog->messages(),ruletools::definitions(*offered));
    });
    QObject::connect(ai,&AiClient::errorOccurred,page,[=](const QString &error) {
        finish("未生成规则。"+error+" 请明确单条规则的设备、条件和动作。");
    });
    QObject::connect(ai,&AiClient::toolRequested,page,[=](const QString &name,const QJsonObject &args) {
        const auto question=ruletools::clarification(name,args);
        if (!question.isEmpty()) {
            if (!dialog->question(question)) {
                finish("已达到澄清次数或长度上限。请用更完整的描述重新开始；未添加。",true);
                return;
            }
            intent->clear();
            intent->setEnabled(true);
            preview->setText("请补充信息："+question);
            syncAI();
            intent->setFocus();
            return;
        }
        Rule r;
        QString error;
        if (!ruletools::parse(name,args,*offered,&r,&error)) { finish(error+" 未添加。"); return; }
        if (!acceptable(r)) { finish("设备状态、规则冲突或数量限制，请核对后重试；未添加。"); return; }
        *draft=r;
        preview->setText("待确认草稿："+r.summary()+"。添加后仍为停用，需另行确认启用。");
        saveDraft->show();
        cancelDraft->show();
    });
    QObject::connect(cancelDraft,&QPushButton::clicked,page,[=]{ finish("草稿已取消，未添加。",true); });
    QObject::connect(saveDraft,&QPushButton::clicked,page,[=] {
        if (!draft->has_value()) return;
        const Rule r=draft->value();
        if (!acceptable(r) || !engine->add(r)) { finish("设备能力或规则冲突，请重新生成；未添加。"); return; }
        render(engine->items().size()-1);
        finish("已保存停用规则："+r.summary()+"。核对后点击启用。",true);
    });
    syncAI();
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
                r.summary()+"\n启用后自动执行，重启后仍生效。确认启用？",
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
