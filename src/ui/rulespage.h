#pragma once
#include "devices/automation.h"
#include "ai/aiclient.h"
#include "ai/ruletools.h"
#include "ai/ruledialog.h"
#include "ruleflowdialog.h"
#include "core/voiceservice.h"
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
inline QWidget *rulesPage(const QList<Device *> &nodes, const ModelConfig &config = ModelConfig{},
                          VoiceService *voiceService=nullptr)
{
    const QPointer<VoiceService> voice(voiceService);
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
    QPushButton *recordRule=nullptr,*cancelVoice=nullptr;
    QLabel *speechStatus=nullptr;
    if (voice) {
        auto *speechRow=new QHBoxLayout;
        recordRule=new QPushButton("语音描述规则");
        recordRule->setObjectName("recordRuleVoice");
        cancelVoice=new QPushButton("取消录音");
        cancelVoice->setObjectName("cancelRuleVoice");
        speechStatus=new QLabel("使用已配置的本地语音 · 识别后核对文字再生成");
        speechStatus->setTextFormat(Qt::PlainText);
        speechStatus->setWordWrap(true);
        speechRow->addWidget(recordRule);
        speechRow->addWidget(cancelVoice);
        speechRow->addWidget(speechStatus,1);
        box->addLayout(speechRow);
    }
    auto *preview=new QLabel("AI 只生成草稿，不会直接控制设备。");
    preview->setObjectName("ruleDraft");
    preview->setTextFormat(Qt::PlainText);
    preview->setWordWrap(true);
    box->addWidget(preview);
    auto *saveDraft=new QPushButton("确认添加草稿（停用）");
    saveDraft->setObjectName("saveRuleDraft");
    auto *editDraft=new QPushButton("可视化检查 / 修改草稿");
    editDraft->setObjectName("editRuleDraft");
    auto *checkDraft=new QPushButton("检查当前状态");
    checkDraft->setObjectName("previewRuleDraft");
    auto *cancelDraft=new QPushButton("取消草稿");
    cancelDraft->setObjectName("cancelRuleDraft");
    auto *draftActions=new QHBoxLayout;
    draftActions->addWidget(saveDraft);
    draftActions->addWidget(editDraft);
    draftActions->addWidget(checkDraft);
    draftActions->addWidget(cancelDraft);
    box->addLayout(draftActions);
    saveDraft->hide();
    cancelDraft->hide();
    editDraft->hide();
    checkDraft->hide();
    auto *create = new QPushButton("可视化新建规则（默认停用）");
    create->setObjectName("newVisualRule");
    create->setEnabled(!nodes.isEmpty());
    box->addWidget(create);
    auto *rules = new QComboBox;
    rules->setObjectName("ruleList");
    auto *toggle = new QPushButton("启用 / 停用");
    toggle->setObjectName("toggleRule");
    auto *editSaved = new QPushButton("查看 / 修改");
    editSaved->setObjectName("editSavedRule");
    auto *checkSaved=new QPushButton("检查当前状态");
    checkSaved->setObjectName("previewSavedRule");
    auto *remove = new QPushButton("删除规则");
    auto *row = new QHBoxLayout;
    row->addWidget(rules,1);
    row->addWidget(toggle);
    row->addWidget(editSaved);
    row->addWidget(checkSaved);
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
    const auto updateSelection=[=] {
        const auto i=rules->currentIndex();
        const bool exists=i>=0 && i<engine->items().size();
        editSaved->setEnabled(exists);
        checkSaved->setEnabled(exists);
        editSaved->setText(exists && engine->items().at(i).enabled ? "查看流程" : "编辑停用规则");
    };
    QObject::connect(rules,QOverload<int>::of(&QComboBox::currentIndexChanged),page,updateSelection);
    const auto render = [=](int index) {
        rules->clear();
        for (const auto &r : engine->items())
            rules->addItem((r.enabled ? "已启用 · " : "停用 · ") + r.summary());
        rules->setCurrentIndex(qMin(index,rules->count()-1));
        toggle->setEnabled(rules->count()>0);
        remove->setEnabled(rules->count()>0);
        updateSelection();
    };
    render(0);

    auto *ai=new AiClient(config,page);
    const auto offered=std::make_shared<ruletools::Catalog>();
    const auto draft=std::make_shared<std::optional<Rule>>();
    const auto dialog=std::make_shared<ruletools::Dialog>();
    const auto capturing=std::make_shared<bool>(false);
    const auto syncAI=[=] {
        const bool continuing=dialog->hasContext();
        generate->setText(continuing ? "回答并继续" : "AI 生成规则");
        intent->setPlaceholderText(continuing ? "直接回答上面的问题，无需重复规则" :
            "描述每日定时或设备状态联动，写明设备 ID");
        generate->setEnabled(intent->isEnabled() && !intent->text().trimmed().isEmpty() &&
            !ruletools::catalog(nodes).targets.isEmpty());
        resetDialog->setEnabled(intent->isEnabled() && continuing);
        if (voice) {
            const auto mode=voice->mode();
            const bool own=voice->owner()==page;
            recordRule->setText(own && mode==VoiceService::Mode::Recording ?
                "停止录音" : "语音描述规则");
            recordRule->setEnabled((own && mode==VoiceService::Mode::Recording) ||
                (mode==VoiceService::Mode::Idle && intent->isEnabled() &&
                 intent->text().trimmed().isEmpty()));
            cancelVoice->setEnabled(own && mode!=VoiceService::Mode::Idle);
        }
    };
    const auto finish=[=](const QString &message,bool reset=false) {
        draft->reset();
        if (reset) { dialog->reset(); intent->clear(); }
        else dialog->retry();
        intent->setEnabled(true);
        saveDraft->hide();
        editDraft->hide();
        checkDraft->hide();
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
    if (voice) {
        QObject::connect(recordRule,&QPushButton::clicked,page,[=] {
            if (!voice) return;
            if (voice->owner()==page && voice->mode()==VoiceService::Mode::Recording) {
                voice->stopRecording();
                return;
            }
            if (voice->mode()!=VoiceService::Mode::Idle || !intent->isEnabled() ||
                !intent->text().trimmed().isEmpty()) return;
            *capturing=true;
            intent->setEnabled(false);
            voice->recordFor(page);
            syncAI();
        });
        QObject::connect(cancelVoice,&QPushButton::clicked,page,[=] {
            if (voice && voice->owner()==page) voice->cancel();
        });
        QObject::connect(voice.data(),&VoiceService::changed,page,[=] {
            if (*capturing) {
                speechStatus->setText(voice->status());
                if (voice->mode()==VoiceService::Mode::Idle) {
                    *capturing=false;
                    intent->setEnabled(true);
                }
            }
            syncAI();
        });
        QObject::connect(voice.data(),&VoiceService::transcriptReadyFor,page,[=](QObject *owner,const QString &text) {
            if (owner!=page || !intent->isEnabled() || !intent->text().isEmpty()) return;
            if (text.size()>intent->maxLength()) {
                speechStatus->setText("识别文本过长，请缩短描述并重新录音。");
                return;
            }
            intent->setText(text);
            intent->setFocus();
            speechStatus->setText("识别完成 · 核对设备 ID 与动作后，再点击 AI 生成规则。");
        });
    }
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
            "同一触发下不同设备的独立开关动作使用 target/on 作为首个动作，其余放 additional_actions 数组；每项 target/on。"
            "附加 AND 状态条件使用 additional_conditions 数组，每项 source/when_on；只在主触发时判断，不会因附加条件变化触发。"
            "若未明确指定设备 ID、开关状态或时间，或者有多条规则、一次性定时、非开关动作、"
            "OR/否定组合、条件分支、需要动作先后/结果条件或任何不能确定的内容，必须调用 clarify_rule 追问。不要猜测，不要补充未请求的动作。"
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
        editDraft->show();
        checkDraft->show();
        cancelDraft->show();
    });
    const auto inspect=[=](const Rule &r,int index) {
        QMessageBox dialog(QMessageBox::Information,"当前状态检查（只读）",
            "当前状态快照，不执行、不改变设备，不代表实际触发或回执。\n"
            "假设主触发发生，按此刻状态判断：\n"+r.summary()+"\n\n"+
            engine->preview(r,index).join("\n"),QMessageBox::Ok,page);
        dialog.setTextFormat(Qt::PlainText);
        dialog.exec();
    };
    QObject::connect(checkDraft,&QPushButton::clicked,page,[=] {
        if (draft->has_value()) inspect(draft->value(),-1);
    });
    QObject::connect(checkSaved,&QPushButton::clicked,page,[=] {
        const auto i=rules->currentIndex();
        if (i>=0 && i<engine->items().size()) inspect(engine->items().at(i),i);
    });
    QObject::connect(editDraft,&QPushButton::clicked,page,[=]{
        if (!draft->has_value()) return;
        RuleFlowDialog editor(draft->value(),ruletools::catalog(nodes),[=](const Rule &r) {
            return acceptable(r)?QString():QString("设备能力已变化或规则冲突，请核对。");
        },page);
        if (editor.exec()!=QDialog::Accepted || !draft->has_value()) return;
        if (!acceptable(editor.value())) { finish("草稿已失效；未添加。"); return; }
        *draft=editor.value();
        preview->setText("已修改草稿："+draft->value().summary()+"。添加后仍为停用，需另行确认启用。");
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
    const auto manualCatalog=[=] {
        ruletools::Catalog result;
        for (auto *node:nodes) {
            const auto id=QString::fromLatin1(node->id());
            result.sources.append(id);
            result.targets.append(id);
        }
        return result;
    };
    const auto validateManual=[=](const Rule &r,int skip=-1) {
        QList<QByteArray> ids;
        for (auto *node:nodes) ids.append(node->id());
        if (!r.valid(ids)) return QString("请选择已登记设备及有效触发方式。");
        if (!canEnable(engine->items(),r,skip)) return QString("规则与已启用规则冲突或形成循环。");
        if (skip<0 && engine->items().size()>=64) return QString("规则数量已达到上限。");
        return QString();
    };
    QObject::connect(create,&QPushButton::clicked,page,[=] {
        Rule r;
        r.time=QTime(8,0);
        RuleFlowDialog editor(r,manualCatalog(),[=](const Rule &next){return validateManual(next);},page);
        if (editor.exec()!=QDialog::Accepted) return;
        if (validateManual(editor.value()).isEmpty() && engine->add(editor.value())) render(engine->items().size()-1);
        else report("规则无效或冲突，未添加。");
    });
    QObject::connect(editSaved,&QPushButton::clicked,page,[=] {
        const auto i=rules->currentIndex();
        if (i<0 || i>=engine->items().size()) return;
        const bool enabled=engine->items().at(i).enabled;
        RuleFlowDialog editor(engine->items().at(i),manualCatalog(),[=](const Rule &r) {
            return validateManual(r,i);
        },page,enabled);
        if (editor.exec()!=QDialog::Accepted || enabled) return;
        if (engine->replaceDisabled(i,editor.value())) render(i);
        else report("规则仍启用或已失效，未修改。");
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
