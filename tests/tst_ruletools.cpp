#include "ui/rulespage.h"
#include "ui/ruleflowdialog.h"
#include <QGraphicsProxyWidget>
#include <QGraphicsView>
#include <QDialogButtonBox>
#include "ai/ruletools.h"
#include "ai/ruledialog.h"
#include <QtTest>
#include <QAbstractButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <memory>

using namespace zoey;
namespace {
template<class T> T *flowField(QDialog *d,const char *name) {
    auto *view=d->findChild<QGraphicsView *>();
    if (!view) return nullptr;
    for (auto *item:view->scene()->items()) {
        auto *proxy=dynamic_cast<QGraphicsProxyWidget *>(item);
        if (proxy && proxy->widget())
            if (auto *result=proxy->widget()->findChild<T *>(name)) return result;
    }
    return nullptr;
}
}


class RuleToolsTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder;
private slots:
    void initTestCase() {
        QVERIFY(folder.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,folder.path());
        QCoreApplication::setOrganizationName("RuleToolsTest");
    }

    void schema() {
        const ruletools::Catalog catalog{{"alpha","beta","readonly"},{"alpha","beta"}};
        const auto schema = ruletools::definitions(catalog);
        QCOMPARE(schema.size(),3);
        Rule draft;
        QString error;
        auto validate = [&](QString name,QJsonObject args) {
            return ruletools::parse(name,args,catalog,&draft,&error);
        };
        QJsonObject daily{{"time","09:30"},{"target","beta"},{"on",true}};
        QVERIFY(validate("daily_rule",daily));
        QCOMPARE(draft.time,QTime(9,30));
        QCOMPARE(draft.target,QByteArray("beta"));
        QVERIFY(!draft.enabled && draft.source.isEmpty());
        daily["source"]="alpha"; daily["when_on"]=false;
        QVERIFY(validate("daily_rule",daily));
        QCOMPARE(draft.source,QByteArray("alpha"));
        QVERIFY(!draft.whenOn);
        daily["time"]="9:30";
        QVERIFY(!validate("daily_rule",daily));
        daily["time"]="24:00";
        QVERIFY(!validate("daily_rule",daily));
        daily["time"]="09:30"; daily.remove("when_on");
        QVERIFY(!validate("daily_rule",daily));

        QJsonObject edge{{"source","readonly"},{"when_on",true},{"target","beta"},{"on",false}};
        QVERIFY(validate("edge_rule",edge));
        QVERIFY(!draft.scheduled() && !draft.turnOn);
        edge["target"]="readonly";
        QVERIFY(!validate("edge_rule",edge));
        edge["target"]="alpha"; edge["source"]="alpha";
        QVERIFY(!validate("edge_rule",edge));
        edge["source"]="missing";
        QVERIFY(!validate("edge_rule",edge));
        edge["source"]="beta"; edge["on"]="false";
        QVERIFY(!validate("edge_rule",edge));
        edge["on"]=false; edge["enabled"]=true;
        QVERIFY(!validate("edge_rule",edge));
        edge.remove("enabled");
        QVERIFY(!validate("unknown",edge));
    }

    void compoundSchema() {
        const ruletools::Catalog catalog{{"alpha","beta","gamma"},{"alpha","beta"}};
        Rule draft;
        QString error;
        QJsonObject args{{"source","alpha"},{"when_on",true},{"target","beta"},{"on",true},
            {"additional_conditions",QJsonArray{QJsonObject{{"source","gamma"},{"when_on",false}}}}};
        QVERIFY(ruletools::parse("edge_rule",args,catalog,&draft,&error));
        QCOMPARE(draft.additionalConditions.size(),1);
        QCOMPARE(draft.additionalConditions.first().source,QByteArray("gamma"));
        QVERIFY(!draft.additionalConditions.first().whenOn && !draft.enabled);
        QVERIFY(ruletools::current(draft,catalog));
        QVERIFY(!ruletools::current(draft,{{"alpha","beta"},{"beta"}}));
        const auto reject=[&](QJsonValue v){
            args["additional_conditions"]=v;
            return !ruletools::parse("edge_rule",args,catalog,&draft,&error);
        };
        QVERIFY(reject(QJsonArray{}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"source","alpha"},{"when_on",false}}}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"source","unknown"},{"when_on",true}}}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"source","gamma"},{"when_on","true"}}}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"source","gamma"},{"when_on",true},{"or",true}}}));
        args={{"time","08:00"},{"target","beta"},{"on",true},
            {"additional_conditions",QJsonArray{QJsonObject{{"source","gamma"},{"when_on",false}}}}};
        QVERIFY(ruletools::parse("daily_rule",args,catalog,&draft,&error));
        QVERIFY(draft.scheduled() && draft.source.isEmpty());
    }
    void fanoutSchema() {
        const ruletools::Catalog catalog{{"alpha","beta","gamma"},{"alpha","beta","gamma"}};
        Rule draft;
        QString error;
        QJsonObject args{{"source","alpha"},{"when_on",true},{"target","beta"},{"on",true},
            {"additional_actions",QJsonArray{QJsonObject{{"target","gamma"},{"on",false}}}}};
        QVERIFY(ruletools::parse("edge_rule",args,catalog,&draft,&error));
        QCOMPARE(draft.actions().size(),2);
        QCOMPARE(draft.actions().last().target,QByteArray("gamma"));
        QVERIFY(!draft.actions().last().turnOn && !draft.enabled);
        QVERIFY(ruletools::current(draft,catalog));
        QVERIFY(!ruletools::current(draft,{{"alpha"},{"beta"}}));
        auto reject=[&](QJsonValue v){
            args["additional_actions"]=v;
            return !ruletools::parse("edge_rule",args,catalog,&draft,&error);
        };
        QVERIFY(reject("gamma"));
        QVERIFY(reject(QJsonArray{}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"target","beta"},{"on",false}}}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"target","alpha"},{"on",true}}}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"target","unknown"},{"on",true}}}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"target","gamma"},{"on","true"}}}));
        QVERIFY(reject(QJsonArray{QJsonObject{{"target","gamma"},{"on",true},{"enabled",true}}}));
    }

    void boundedDialog() {
        ruletools::Dialog dialog;
        QVERIFY(!dialog.begin("  "));
        QVERIFY(dialog.begin("每天打开设备"));
        QVERIFY(!dialog.begin("并发请求"));
        QCOMPARE(dialog.messages().size(),1);
        QVERIFY(dialog.question("几点？"));
        QVERIFY(dialog.hasContext());
        QVERIFY(dialog.begin("晚上八点"));
        QCOMPARE(dialog.messages().size(),3);
        QCOMPARE(dialog.messages().at(1).content,QString("几点？"));
        QVERIFY(dialog.messages().at(1).role==ChatMessage::Role::Assistant);
        dialog.retry();
        QVERIFY(dialog.begin("晚上九点"));
        QCOMPARE(dialog.messages().last().content,QString("晚上九点"));
        QVERIFY(dialog.question("哪个设备？"));
        QVERIFY(dialog.begin("另一个"));
        QVERIFY(dialog.question("请明确 ID"));
        QVERIFY(dialog.begin("beta"));
        QVERIFY(!dialog.question("又一个问题"));
        dialog.reset();
        QVERIFY(!dialog.hasContext());
        QVERIFY(dialog.begin("独立的新规则"));
        QCOMPARE(dialog.messages().size(),1);
        dialog.reset();
        QVERIFY(!dialog.begin(QString(4097,'a')));
    }

    void cancelledRequest() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        ModelConfig config;
        config.port=server.serverPort();
        {
            AiClient client(config);
            client.requestTool("test","test",ruletools::definitions({{"alpha"},{"beta"}}));
            QCOMPARE(config.runtime->requests,1);
        }
        QCOMPARE(config.runtime->requests,0);
    }

    void integration() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        QJsonArray calls;
        QJsonObject observed;
        connect(&server,&QTcpServer::newConnection,this,[&] {
            auto *socket=server.nextPendingConnection();
            connect(socket,&QTcpSocket::readyRead,socket,[&,socket] {
                auto data=socket->property("buffer").toByteArray()+socket->readAll();
                socket->setProperty("buffer",data);
                const int pos=data.indexOf("\r\n\r\n");
                if (pos<0) return;
                const auto doc=QJsonDocument::fromJson(data.mid(pos+4));
                if (!doc.isObject()) return;
                observed=doc.object();
                const QJsonObject message{{"role","assistant"},{"tool_calls",calls}};
                const QJsonObject choice{{"finish_reason","tool_calls"},{"message",message}};
                const auto body=QJsonDocument(QJsonObject{{"choices",QJsonArray{choice}}}).toJson();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+
                    QByteArray::number(body.size())+"\r\n\r\n"+body);
                socket->disconnectFromHost();
            });
        });
        const auto call=[](QString name,QString args) {
            return QJsonObject{{"type","function"},{"id","call_1"},
                {"function",QJsonObject{{"name",name},{"arguments",args}}}};
        };
        ModelConfig config;
        config.port=server.serverPort();
        Device a(QByteArray("alpha")),b(QByteArray("beta")),c(QByteArray("gamma"));
        QTRY_VERIFY_WITH_TIMEOUT(a.available() && b.available() && c.available(),10000);
        QTemporaryDir voiceFiles;
        QVERIFY(voiceFiles.isValid());
        const auto makeFile=[&](const QString &name,const QByteArray &body,bool executable) {
            QFile file(voiceFiles.filePath(name));
            if (!file.open(QIODevice::WriteOnly) || file.write(body)<0) return QString();
            file.close();
            if (executable && !file.setPermissions(QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)) return QString();
            return file.fileName();
        };
        VoiceConfig speech;
        speech.model=makeFile("model.bin","fixture",false);
        speech.recorder=makeFile("record","#!/bin/sh\ndd if=/dev/zero bs=16000 count=2 2>/dev/null\n",true);
        speech.recognizer=makeFile("recognize","#!/bin/sh\nwhile [ $# -gt 0 ]; do if [ \"$1\" = -of ]; then printf 'alpha 开启时打开 beta\\n' > \"$2.txt\"; exit; fi; shift; done; exit 1\n",true);
        QVERIFY(!speech.model.isEmpty() && !speech.recorder.isEmpty() && !speech.recognizer.isEmpty());
        VoiceService voice(speech);
        QSignalSpy untargeted(&voice,&VoiceService::transcriptReady);
        std::unique_ptr<QWidget> page(ui::rulesPage({&a,&b,&c},config,&voice));
        page->show();
        auto *intent=page->findChild<QLineEdit *>("ruleIntent");
        auto *generate=page->findChild<QPushButton *>("generateRule");
        auto *preview=page->findChild<QLabel *>("ruleDraft");
        auto *reset=page->findChild<QPushButton *>("resetRuleDialog");
        auto *save=page->findChild<QPushButton *>("saveRuleDraft");
        auto *cancel=page->findChild<QPushButton *>("cancelRuleDraft");
        auto *editDraft=page->findChild<QPushButton *>("editRuleDraft");
        auto *checkDraft=page->findChild<QPushButton *>("previewRuleDraft");
        auto *checkSaved=page->findChild<QPushButton *>("previewSavedRule");
        auto *editSaved=page->findChild<QPushButton *>("editSavedRule");
        auto *recordRule=page->findChild<QPushButton *>("recordRuleVoice");
        auto *newVisual=page->findChild<QPushButton *>("newVisualRule");
        auto *rules=page->findChild<QComboBox *>("ruleList");
        auto *toggle=page->findChild<QPushButton *>("toggleRule");
        auto *log=page->findChild<QPlainTextEdit *>("ruleLog");
        QVERIFY(intent && generate && preview && reset && save && cancel && editDraft && editSaved && newVisual && rules && toggle && log && recordRule && checkDraft && checkSaved);
        const auto good=call("edge_rule",R"({"source":"alpha","when_on":true,"target":"beta","on":true})");
        intent->setText("开启后联动另一台");
        calls=QJsonArray{call("clarify_rule",R"({"question":"请明确两个设备 ID"})")};
        generate->click();
        QTRY_VERIFY(intent->isEnabled());
        QVERIFY(preview->text().contains("请明确"));
        QVERIFY(!save->isVisible());
        QCOMPARE(rules->count(),0);
        QVERIFY(intent->text().isEmpty());
        QVERIFY(reset->isEnabled());
        intent->setText("alpha 开启时打开 beta");
        calls=QJsonArray{call("clarify_rule",R"({"question":"目标是开启还是关闭？"})")};
        generate->click();
        QTRY_VERIFY(intent->isEnabled());
        auto messages=observed.value("messages").toArray();
        QCOMPARE(messages.size(),4);
        QCOMPARE(messages.at(1).toObject().value("content").toString(),QString("开启后联动另一台"));
        QCOMPARE(messages.at(2).toObject().value("role").toString(),QString("assistant"));
        QCOMPARE(messages.at(2).toObject().value("content").toString(),QString("请明确两个设备 ID"));
        QCOMPARE(messages.at(3).toObject().value("content").toString(),QString("alpha 开启时打开 beta"));
        intent->setText("打开");
        calls=QJsonArray{good};
        generate->click();
        QTRY_VERIFY(save->isVisible());
        messages=observed.value("messages").toArray();
        QCOMPARE(messages.size(),6);
        QCOMPARE(messages.last().toObject().value("content").toString(),QString("打开"));
        QCOMPARE(rules->count(),0);
        cancel->click();
        QVERIFY(!save->isVisible());
        intent->setText("新规则");
        calls=QJsonArray{call("clarify_rule",R"({"question":"请明确动作"})")};
        generate->click();
        QTRY_VERIFY(intent->isEnabled());
        reset->click();
        QVERIFY(!reset->isEnabled());
        intent->setText("alpha 开启时打开 beta");
        for (const auto &invalid : {QJsonArray{good,good},
            QJsonArray{call("edge_rule",R"({"source":"alpha","when_on":true,"target":"unknown","on":true})")}}) {
            calls=invalid;
            generate->click();
            QTRY_VERIFY(intent->isEnabled());
            QVERIFY(!save->isVisible());
            QCOMPARE(observed.value("messages").toArray().size(),2);
            QCOMPARE(rules->count(),0);
        }
        calls=QJsonArray{call("daily_rule",R"({"time":"09:30","source":"alpha","when_on":true,"target":"beta","on":false})")};
        generate->click();
        QTRY_VERIFY(save->isVisible());
        QVERIFY(preview->text().contains("09:30"));
        // The generated rule can be visually corrected without another LLM request.
        QTimer::singleShot(100,[&] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto *time=flowField<QTimeEdit>(d,"flowTime");
            auto *buttons=d->findChild<QDialogButtonBox *>();
            QVERIFY(time && buttons);
            auto *view=d->findChild<QGraphicsView *>();
            QList<ui::RuleFlowCard *> cards;
            QList<QGraphicsLineItem *> lines;
            for (auto *item:view->scene()->items()) {
                if (auto *card=dynamic_cast<ui::RuleFlowCard *>(item)) cards.append(card);
                if (auto *line=dynamic_cast<QGraphicsLineItem *>(item)) lines.append(line);
            }
            QCOMPARE(cards.size(),3);
            QCOMPARE(lines.size(),2);
            auto before0=lines.at(0)->line(),before1=lines.at(1)->line();
            cards.first()->setPos(cards.first()->pos()+QPointF(0,20));
            QVERIFY(lines.at(0)->line()!=before0 || lines.at(1)->line()!=before1);
            time->setTime(QTime(21,45));
            const auto dir=qEnvironmentVariable("ZOEY_PREVIEW");
            if (!dir.isEmpty()) QVERIFY(d->grab().save(dir+"/rule-flow.png"));
            buttons->button(QDialogButtonBox::Ok)->click();
        });
        editDraft->click();
        QVERIFY(preview->text().contains("21:45"));
        QCOMPARE(rules->count(),0);
        cancel->click();
        QCOMPARE(rules->count(),0);
        intent->setText("alpha 开启时打开 beta");
        calls=QJsonArray{good};
        generate->click();
        QTRY_VERIFY(save->isVisible());
        QCOMPARE(observed.value("tools").toArray().size(),3);
        QVERIFY(preview->text().contains("alpha") && preview->text().contains("beta"));
        QVERIFY(checkDraft->isVisible());
        const auto beforePreview=observed;
        QTimer::singleShot(100,[] {
            auto *d=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(d);
            QVERIFY(d->text().contains("条件未满足"));
            QVERIFY(d->text().contains("不执行"));
            d->button(QMessageBox::Ok)->click();
        });
        checkDraft->click();
        QCOMPARE(observed,beforePreview);
        QCOMPARE(rules->count(),0);
        QVERIFY(!a.powered() && !b.powered());
        cancel->click();
        QVERIFY(!save->isVisible());
        QCOMPARE(rules->count(),0);
        intent->clear();
        const auto priorRequest=observed;
        QVERIFY(recordRule->isEnabled());
        recordRule->click();
        QTRY_COMPARE_WITH_TIMEOUT(intent->text(),QString("alpha 开启时打开 beta"),5000);
        QCOMPARE(untargeted.count(),0);
        QCOMPARE(observed,priorRequest); // voice does not invoke LLM or create rule
        QCOMPARE(rules->count(),0);
        generate->click();
        QTRY_VERIFY(save->isVisible());
        save->click();
        QCOMPARE(rules->count(),1);
        QVERIFY(rules->currentText().contains("停用"));
        QVERIFY(editSaved->isEnabled());
        QVERIFY(checkSaved->isEnabled());
        QTimer::singleShot(100,[] {
            auto *d=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(d);
            QVERIFY(d->text().contains("当前状态"));
            d->button(QMessageBox::Ok)->click();
        });
        checkSaved->click();
        QVERIFY(rules->currentText().contains("停用") && !a.powered() && !b.powered());
        // Attempt a self-link: acceptance disabled. Correct it, change action,
        // then cancel to verify the stored rule stays untouched.
        QTimer::singleShot(100,[&] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto *target=flowField<QComboBox>(d,"flowTarget");
            auto *action=flowField<QComboBox>(d,"flowAction");
            auto *buttons=d->findChild<QDialogButtonBox *>();
            QVERIFY(target && action && buttons);
            target->setCurrentIndex(target->findData(QByteArray("alpha")));
            QVERIFY(!buttons->button(QDialogButtonBox::Ok)->isEnabled());
            target->setCurrentIndex(target->findData(QByteArray("beta")));
            QVERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());
            action->setCurrentIndex(1);
            buttons->button(QDialogButtonBox::Cancel)->click();
        });
        editSaved->click();
        QVERIFY(rules->currentText().contains("打开 beta"));
        // Changes to a disabled rule persist in place, not as duplicate rules.
        QTimer::singleShot(100,[] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto *action=flowField<QComboBox>(d,"flowAction");
            QVERIFY(action);
            action->setCurrentIndex(1);
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        editSaved->click();
        QCOMPARE(rules->count(),1);
        QVERIFY(rules->currentText().contains("关闭 beta"));
        QTimer::singleShot(100,[] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            flowField<QComboBox>(d,"flowAction")->setCurrentIndex(0);
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        editSaved->click();
        QVERIFY(rules->currentText().contains("打开 beta"));
        a.request(true);
        QTRY_VERIFY(a.powered() && a.available());
        QVERIFY(!b.powered());
        a.request(false);
        QTRY_VERIFY(!a.powered() && a.available());

        // Explicit confirmation enables the saved rule, then no model service is needed.
        QTimer::singleShot(100,[] {
            if (auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                dialog->button(QMessageBox::Yes)->click();
        });
        toggle->click();
        QVERIFY(rules->currentText().contains("已启用"));
        QVERIFY(editSaved->isEnabled());
        QCOMPARE(editSaved->text(),QString("查看流程"));
        QTimer::singleShot(100,[] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto *target=flowField<QComboBox>(d,"flowTarget");
            QVERIFY(target && !target->isEnabled());
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        editSaved->click();
        QVERIFY(rules->currentText().contains("已启用"));
        // A duplicate active condition/action may not become a new draft.
        intent->setText("alpha 开启时打开 beta");
        generate->click();
        QTRY_VERIFY(intent->isEnabled());
        QVERIFY(!save->isVisible());
        QCOMPARE(rules->count(),1);
        // A multi-action AI draft uses one tool call and all targets are visible.
        intent->setText("每天 22:30 且 alpha 开启时打开 beta 和 gamma");
        calls=QJsonArray{call("daily_rule",R"({"time":"22:30","target":"beta","on":true,"additional_actions":[{"target":"gamma","on":true}],"additional_conditions":[{"source":"alpha","when_on":true}]})")};
        generate->click();
        QTRY_VERIFY(save->isVisible());
        QVERIFY(preview->text().contains("打开 beta") && preview->text().contains("打开 gamma"));
        QTimer::singleShot(100,[] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto *target=flowField<QComboBox>(d,"flowTarget2");
            auto *action=flowField<QComboBox>(d,"flowAction2");
            QVERIFY(target && action);
            QCOMPARE(target->currentData().toByteArray(),QByteArray("gamma"));
            auto *guard=flowField<QComboBox>(d,"flowGuardSource1");
            auto *guardState=flowField<QComboBox>(d,"flowGuardState1");
            QVERIFY(guard && guardState);
            QCOMPARE(guard->currentData().toByteArray(),QByteArray("alpha"));
            guardState->setCurrentIndex(1);
            action->setCurrentIndex(1);
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        editDraft->click();
        QVERIFY(preview->text().contains("关闭 gamma") && preview->text().contains("alpha 关闭"));
        cancel->click();
        QCOMPARE(rules->count(),1);
        server.close();
        a.request(true);
        QTRY_VERIFY_WITH_TIMEOUT(b.powered() && b.available(),7000);
        QVERIFY(log->toPlainText().contains("节点确认已开启"));
        // Manual visual authoring remains available after the model is gone.
        QTimer::singleShot(100,[] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto *time=flowField<QTimeEdit>(d,"flowTime");
            auto *target=flowField<QComboBox>(d,"flowTarget");
            QVERIFY(time && target);
            time->setTime(QTime(22,10));
            target->setCurrentIndex(target->findData(QByteArray("beta")));
            auto *add=d->findChild<QPushButton *>("flowAddAction");
            auto *remove=d->findChild<QPushButton *>("flowRemoveAction");
            auto *buttons=d->findChild<QDialogButtonBox *>();
            QVERIFY(add && remove && buttons && add->isEnabled());
            add->click();
            auto *extra=flowField<QComboBox>(d,"flowTarget2");
            QVERIFY(extra && !buttons->button(QDialogButtonBox::Ok)->isEnabled());
            extra->setCurrentIndex(extra->findData(QByteArray("beta")));
            QVERIFY(!buttons->button(QDialogButtonBox::Ok)->isEnabled());
            remove->click();
            QVERIFY(!flowField<QComboBox>(d,"flowTarget2"));
            QVERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());
            add->click();
            extra=flowField<QComboBox>(d,"flowTarget2");
            QVERIFY(extra);
            extra->setCurrentIndex(extra->findData(QByteArray("gamma")));
            QVERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());
            auto *view=d->findChild<QGraphicsView *>();
            int cards=0,lines=0;
            for (auto *item:view->scene()->items()) {
                if (dynamic_cast<ui::RuleFlowCard *>(item)) ++cards;
                if (dynamic_cast<QGraphicsLineItem *>(item)) ++lines;
            }
            QCOMPARE(cards,4);
            QCOMPARE(lines,3);
            auto *addGuard=d->findChild<QPushButton *>("flowAddGuard");
            auto *removeGuard=d->findChild<QPushButton *>("flowRemoveGuard");
            QVERIFY(addGuard && removeGuard && addGuard->isEnabled());
            addGuard->click();
            auto *guard=flowField<QComboBox>(d,"flowGuardSource1");
            QVERIFY(guard && !buttons->button(QDialogButtonBox::Ok)->isEnabled());
            guard->setCurrentIndex(guard->findData(QByteArray("alpha")));
            QVERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());
            removeGuard->click();
            QVERIFY(!flowField<QComboBox>(d,"flowGuardSource1"));
            addGuard->click();
            guard=flowField<QComboBox>(d,"flowGuardSource1");
            QVERIFY(guard);
            guard->setCurrentIndex(guard->findData(QByteArray("alpha")));
            QVERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());
            cards=lines=0;
            for (auto *item:view->scene()->items()) {
                if (dynamic_cast<ui::RuleFlowCard *>(item)) ++cards;
                if (dynamic_cast<QGraphicsLineItem *>(item)) ++lines;
            }
            QCOMPARE(cards,5);
            QCOMPARE(lines,4);
            const auto dir=qEnvironmentVariable("ZOEY_PREVIEW");
            if (!dir.isEmpty()) QVERIFY(d->grab().save(dir+"/rule-fanout.png"));
            buttons->button(QDialogButtonBox::Ok)->click();
        });
        newVisual->click();
        QCOMPARE(rules->count(),2);
        QVERIFY(rules->currentText().contains("停用") && rules->currentText().contains("22:10"));
        QVERIFY(rules->currentText().contains("打开 beta") && rules->currentText().contains("打开 gamma"));
        QVERIFY(rules->currentText().contains("alpha 开启"));
    }
};
QTEST_MAIN(RuleToolsTest)
#include "tst_ruletools.moc"
