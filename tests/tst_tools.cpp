#include "ui/deviceview.h"
#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonDocument>
#include <memory>

using namespace zoey;

class ToolTest : public QObject {
    Q_OBJECT
private slots:
    void schema() {
        using namespace zoey::tools;
        QCOMPARE(definitions("alpha",false).size(),1);
        QCOMPARE(definitions("alpha",true).size(),2);
        QJsonObject args{{"device_id","alpha"}};
        QVERIFY(validate("get_device_state",args,"alpha",false) == Action::Read);
        QVERIFY(validate("set_device_power",args,"alpha",true) == Action::Invalid);
        args["on"] = "true";
        QVERIFY(validate("set_device_power",args,"alpha",true) == Action::Invalid);
        args["on"] = true;
        QVERIFY(validate("set_device_power",args,"beta",true) == Action::Invalid);
        QVERIFY(validate("set_device_power",args,"alpha",false) == Action::Invalid);
        QVERIFY(validate("set_device_power",args,"alpha",true) == Action::On);
        QVERIFY(validate("unknown",args,"alpha",true) == Action::Invalid);
        args["on"] = false;
        QVERIFY(validate("set_device_power",args,"alpha",true) == Action::Off);
        args["topic"] = "untrusted";
        QVERIFY(validate("set_device_power",args,"alpha",true) == Action::Invalid);
    }

    void integration() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        QJsonObject observed;
        QJsonArray calls;
        connect(&server,&QTcpServer::newConnection,this,[&] {
            auto *socket = server.nextPendingConnection();
            connect(socket,&QTcpSocket::readyRead,socket,[&,socket] {
                auto data = socket->property("buffer").toByteArray() + socket->readAll();
                socket->setProperty("buffer",data);
                const auto pos = data.indexOf("\r\n\r\n");
                if (pos < 0) return;
                const auto doc = QJsonDocument::fromJson(data.mid(pos+4));
                if (!doc.isObject()) return;
                observed = doc.object();
                const QJsonObject msg{{"role","assistant"},{"content","ON"},{"tool_calls",calls}};
                const QJsonObject choice{{"finish_reason","tool_calls"},{"message",msg}};
                const auto body = QJsonDocument(QJsonObject{{"choices",QJsonArray{choice}}}).toJson();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        ModelConfig config;
        config.port = server.serverPort();
        Device node;
        QTRY_VERIFY_WITH_TIMEOUT(node.available(),10000);
        QVERIFY(!node.powered());
        QSignalSpy results(&node,&Device::result);
        std::unique_ptr<QWidget> page(ui::deviceView(&node,config));
        page->show();
        auto *input = page->findChild<QLineEdit *>("deviceIntent");
        auto *ask = page->findChild<QPushButton *>("chip");
        auto *confirm = page->findChild<QPushButton *>("confirmPower");
        auto *cancel = page->findChild<QPushButton *>("cancelPower");
        QLabel *receipt = nullptr;
        for (auto *label : page->findChildren<QLabel *>())
            if (label->property("deviceReceipt").toBool()) receipt = label;
        QVERIFY(input && ask && confirm && cancel && receipt);
        const auto call = [](QString name,QString args) {
            return QJsonObject{{"type","function"},{"id","call_1"},
                {"function",QJsonObject{{"name",name},{"arguments",args}}}};
        };
        const auto write = call("set_device_power",R"({"device_id":"alpha","on":true})");
        input->setText("查询状态");
        calls = QJsonArray{call("get_device_state",R"({"device_id":"alpha"})")};
        ask->click();
        QTRY_VERIFY(input->isEnabled());
        QCOMPARE(receipt->text(), QString("alpha · ") + node.description());
        QCOMPARE(observed.value("tools").toArray().size(),2);
        QCOMPARE(observed.value("tool_choice").toString(),QString("auto"));
        input->setText("打开当前设备");
        for (const auto &invalid : {QJsonArray{}, QJsonArray{write,write},
                QJsonArray{call("set_device_power","not-json")},
                QJsonArray{call("set_device_power",R"({"device_id":"beta","on":true})")}}) {
            calls = invalid;
            ask->click();
            QTRY_VERIFY(input->isEnabled());
            QVERIFY(!confirm->isVisible());
            QVERIFY(!node.powered());
        }
        calls = QJsonArray{write};
        ask->click();
        QTRY_VERIFY(confirm->isVisible());
        QVERIFY(confirm->text().contains("alpha"));
        cancel->click();
        QVERIFY(!node.powered());
        QCOMPARE(results.count(),0);
        ask->click();
        QTRY_VERIFY(confirm->isVisible());
        QVERIFY(node.available());
        confirm->click();
        QTRY_COMPARE_WITH_TIMEOUT(results.count(),1,6000);
        QVERIFY(results.first().first().toBool());
        QVERIFY(node.powered());
    }
};
QTEST_MAIN(ToolTest)
#include "tst_tools.moc"
