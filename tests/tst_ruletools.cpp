#include "ui/rulespage.h"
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
        Device a(QByteArray("alpha")),b(QByteArray("beta"));
        QTRY_VERIFY_WITH_TIMEOUT(a.available() && b.available(),10000);
        std::unique_ptr<QWidget> page(ui::rulesPage({&a,&b},config));
        page->show();
        auto *intent=page->findChild<QLineEdit *>("ruleIntent");
        auto *generate=page->findChild<QPushButton *>("generateRule");
        auto *preview=page->findChild<QLabel *>("ruleDraft");
        auto *reset=page->findChild<QPushButton *>("resetRuleDialog");
        auto *save=page->findChild<QPushButton *>("saveRuleDraft");
        auto *cancel=page->findChild<QPushButton *>("cancelRuleDraft");
        auto *rules=page->findChild<QComboBox *>("ruleList");
        auto *toggle=page->findChild<QPushButton *>("toggleRule");
        auto *log=page->findChild<QPlainTextEdit *>("ruleLog");
        QVERIFY(intent && generate && preview && reset && save && cancel && rules && toggle && log);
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
        cancel->click();
        QCOMPARE(rules->count(),0);
        intent->setText("alpha 开启时打开 beta");
        calls=QJsonArray{good};
        generate->click();
        QTRY_VERIFY(save->isVisible());
        QCOMPARE(observed.value("tools").toArray().size(),3);
        QVERIFY(preview->text().contains("alpha") && preview->text().contains("beta"));
        QCOMPARE(rules->count(),0);
        QVERIFY(!a.powered() && !b.powered());
        cancel->click();
        QVERIFY(!save->isVisible());
        QCOMPARE(rules->count(),0);
        intent->setText("alpha 开启时打开 beta");
        generate->click();
        QTRY_VERIFY(save->isVisible());
        save->click();
        QCOMPARE(rules->count(),1);
        QVERIFY(rules->currentText().contains("停用"));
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
        // A duplicate active condition/action may not become a new draft.
        intent->setText("alpha 开启时打开 beta");
        generate->click();
        QTRY_VERIFY(intent->isEnabled());
        QVERIFY(!save->isVisible());
        QCOMPARE(rules->count(),1);
        server.close();
        a.request(true);
        QTRY_VERIFY_WITH_TIMEOUT(b.powered() && b.available(),7000);
        QVERIFY(log->toPlainText().contains("节点确认已开启"));
    }
};
QTEST_MAIN(RuleToolsTest)
#include "tst_ruletools.moc"
