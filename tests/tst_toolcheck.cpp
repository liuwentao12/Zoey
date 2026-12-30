#include "ui/toolcheck.h"
#include <QtTest>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>

using namespace zoey;

class ToolCheckTest : public QObject {
    Q_OBJECT
private slots:
    void check() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        QJsonObject observed;
        enum Response { Good, WrongNonce, Truncated, Plain } response=Good;
        int requests=0;
        connect(&server,&QTcpServer::newConnection,this,[&] {
            auto *socket=server.nextPendingConnection();
            connect(socket,&QTcpSocket::readyRead,socket,[&,socket] {
                const auto data=socket->property("buffer").toByteArray()+socket->readAll();
                socket->setProperty("buffer",data);
                const int pos=data.indexOf("\r\n\r\n");
                if (pos<0) return;
                const auto doc=QJsonDocument::fromJson(data.mid(pos+4));
                if (!doc.isObject()) return;
                observed=doc.object();
                ++requests;
                QJsonObject msg{{"content","普通回复"}};
                if (response!=Plain) {
                    const auto fn=observed.value("tools").toArray().first().toObject().value("function").toObject();
                    const auto nonce=fn.value("parameters").toObject().value("properties").toObject()
                        .value("nonce").toObject().value("enum").toArray().first().toString();
                    QJsonObject args{{"nonce",response==WrongNonce?"wrong":nonce},{"ok",true}};
                    QJsonObject function{{"name",fn.value("name")},{"arguments",QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact))}};
                    msg["tool_calls"]=QJsonArray{QJsonObject{{"type","function"},{"function",function}}};
                }
                const QJsonObject choice{{"finish_reason",response==Truncated?"length":"stop"},{"message",msg}};
                const auto body=QJsonDocument(QJsonObject{{"choices",QJsonArray{choice}}}).toJson();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+
                    QByteArray::number(body.size())+"\r\n\r\n"+body);
                socket->disconnectFromHost();
            });
        });
        ModelConfig config;
        config.port=server.serverPort();
        config.runtime->id="test-model";
        config.runtime->managed=true;
        config.runtime->ready=true;
        config.runtime->profile.tokens=16;
        config.runtime->profile.thinking=true;
        ui::ToolCheck view(config);
        view.show();
        auto *button=view.findChild<QPushButton *>("modelToolCheck");
        auto *status=view.findChild<QLabel *>("modelToolStatus");
        QVERIFY(button && status && button->isEnabled());
        button->click();
        QTRY_VERIFY(status->text().contains("自检通过"));
        QVERIFY(status->text().contains("test-model"));
        QCOMPARE(requests,1);
        QVERIFY(!observed.value("chat_template_kwargs").toObject().value("enable_thinking").toBool());
        QVERIFY(observed.value("max_tokens").toInt()>=256);
        QCOMPARE(observed.value("tool_choice").toString(),QString("auto"));
        QVERIFY(!observed.value("parallel_tool_calls").toBool());
        QVERIFY(button->isEnabled());

        response=WrongNonce;
        button->click();
        QTRY_VERIFY(status->text().contains("参数不匹配"));
        response=Truncated;
        button->click();
        QTRY_VERIFY(status->text().contains("截断"));
        response=Plain;
        button->click();
        QTRY_VERIFY(status->text().contains("未返回工具调用"));
        config.runtime->profile.tools=false;
        QTRY_VERIFY(!button->isEnabled());

        // Ordinary chat is unaffected by the tool-specific token/thinking settings.
        AiClient client(config);
        QSignalSpy reply(&client,&AiClient::replyReceived);
        client.sendMessage({{ChatMessage::Role::User,"普通消息"}});
        QTRY_COMPARE(reply.count(),1);
        QCOMPARE(observed.value("max_tokens").toInt(),16);
        QVERIFY(observed.value("chat_template_kwargs").toObject().value("enable_thinking").toBool());
    }
};
QTEST_MAIN(ToolCheckTest)
#include "tst_toolcheck.moc"
