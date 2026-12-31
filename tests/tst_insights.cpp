#include "ui/insightpanel.h"
#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace zoey;

class InsightTest : public QObject {
    Q_OBJECT
private slots:
    void detector() {
        AnomalyDetector detector(4);
        Telemetry sample;
        sample.memoryPercent=91;
        QVERIFY(detector.observe(sample).empty());
        QVERIFY(detector.observe(sample).empty());
        sample.memoryPercent.reset(); // missing is never high or recovered
        QVERIFY(detector.observe(sample).empty());
        sample.memoryPercent=94;
        QVERIFY(detector.observe(sample).empty());
        QVERIFY(detector.observe(sample).empty());
        auto events=detector.observe(sample);
        QCOMPARE(events.size(),size_t(1));
        QVERIFY(events[0].raised && events[0].metric==AnomalyMetric::Memory);
        QVERIFY(detector.observe(sample).empty());
        sample.memoryPercent=87; // hysteresis
        QVERIFY(detector.observe(sample).empty());
        sample.memoryPercent.reset();
        QVERIFY(detector.observe(sample).empty());
        sample.memoryPercent=85;
        QVERIFY(detector.observe(sample).empty());
        QVERIFY(detector.observe(sample).empty());
        events=detector.observe(sample);
        QCOMPARE(events.size(),size_t(1));
        QVERIFY(!events[0].raised);
        sample.diskPercent=95; sample.load1=7;
        detector.observe(sample); detector.observe(sample);
        events=detector.observe(sample);
        QCOMPARE(events.size(),size_t(2));
        QVERIFY(events[0].metric==AnomalyMetric::Disk && events[1].metric==AnomalyMetric::Load);
        sample.load1=4;
        detector.observe(sample); detector.observe(sample);
        events=detector.observe(sample);
        QCOMPARE(events.size(),size_t(1));
        QVERIFY(!events[0].raised && events[0].metric==AnomalyMetric::Load);
    }

    void history() {
        QTemporaryDir settings;
        QVERIFY(settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
        QCoreApplication::setOrganizationName("InsightHistoryTest");
        ModelConfig config;
        int active=0;
        {
            ui::InsightPanel panel(config,[]{return false;},[&](int n){active=n;});
            panel.observeDevice("history-node",true);
            panel.observeDevice("history-node",false);
            QCOMPARE(active,1);
            panel.observeDevice("history-node",true);
            QCOMPARE(active,0);
        }
        {
            ui::InsightPanel panel(config,[]{return false;},[&](int n){active=n;});
            auto *list=panel.findChild<QListWidget *>("insightEvents");
            auto *clear=panel.findChild<QPushButton *>("insightClearHistory");
            QVERIFY(list && clear);
            QCOMPARE(list->count(),2);
            QCOMPARE(active,0);
            QVERIFY(list->item(0)->text().contains("历史") && list->item(0)->text().contains("恢复"));
            QVERIFY(list->item(1)->text().contains("history-node"));
            panel.observeDevice("history-node",false); // no stale online baseline
            QCOMPARE(active,0);
            QCOMPARE(list->count(),2);
            panel.observeDevice("current-node",true);
            panel.observeDevice("current-node",false);
            QCOMPARE(active,1);
            QCOMPARE(list->count(),3);
            clear->click();
            QCOMPARE(list->count(),1);
            QCOMPARE(active,1);
            QVERIFY(list->item(0)->text().contains("current-node"));
        }
        ui::InsightPanel panel(config,[]{return false;},[&](int n){active=n;});
        auto *list=panel.findChild<QListWidget *>("insightEvents");
        QCOMPARE(list->count(),1);
        QCOMPARE(active,0);
        QVERIFY(list->item(0)->text().contains("历史") && list->item(0)->text().contains("current-node"));
        const bool wasSimulation=qEnvironmentVariableIsSet("ZOEY_SIMULATED");
        const auto previous=qgetenv("ZOEY_SIMULATED");
        if (wasSimulation) qunsetenv("ZOEY_SIMULATED"); else qputenv("ZOEY_SIMULATED","1");
        {
            ui::InsightPanel isolated(config,[]{return false;},[](int){});
            QCOMPARE(isolated.findChild<QListWidget *>("insightEvents")->count(),0);
        }
        if (wasSimulation) qputenv("ZOEY_SIMULATED",previous); else qunsetenv("ZOEY_SIMULATED");
    }

    void proactive() {
        QTemporaryDir settings;
        QVERIFY(settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
        QCoreApplication::setOrganizationName("InsightTest");
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        QJsonObject observed;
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
                const QJsonObject msg{{"content","内存持续偏高，检查进程占用。"}};
                const QJsonObject choice{{"message",msg}};
                const auto body=QJsonDocument(QJsonObject{{"choices",QJsonArray{choice}}}).toJson();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+
                    QByteArray::number(body.size())+"\r\n\r\n"+body);
                socket->disconnectFromHost();
            });
        });
        ModelConfig config;
        config.port=server.serverPort();
        config.runtime->managed=true;
        config.runtime->ready=true;
        int active=0;
        bool idle=false;
        ui::InsightPanel panel(config,[&]{return idle;},[&](int n){active=n;});
        panel.show();
        auto *list=panel.findChild<QListWidget *>("insightEvents");
        auto *automatic=panel.findChild<QCheckBox *>("insightAutoAnalysis");
        QVERIFY(list && automatic);
        automatic->setChecked(true);
        Telemetry sample; sample.memoryPercent=95;
        panel.observe(sample); panel.observe(sample); panel.observe(sample);
        QCOMPARE(active,1);
        QCOMPARE(list->count(),1);
        QCOMPARE(requests,0);
        QVERIFY(list->item(0)->text().contains("95"));
        idle=true;
        panel.analyzeIfReady();
        QTRY_VERIFY_WITH_TIMEOUT(list->item(0)->text().contains("检查进程占用"),4000);
        QCOMPARE(requests,1);
        QVERIFY(!observed.contains("tools"));
        QVERIFY(QJsonDocument(observed).toJson().contains("95"));
        panel.observe(sample);
        panel.analyzeIfReady();
        QCOMPARE(requests,1);

        // Previously unseen offline nodes do not generate false alarms.
        automatic->setChecked(false);
        panel.observeDevice("fixture",false);
        QCOMPARE(active,1);
        panel.observeDevice("fixture",true);
        panel.observeDevice("fixture",false);
        QCOMPARE(active,2);
        QCOMPARE(list->count(),2);
        panel.observeDevice("fixture",false);
        QCOMPARE(list->count(),2);
        panel.observeDevice("fixture",true);
        QCOMPARE(active,1);
        QVERIFY(list->item(0)->text().contains("恢复"));
        automatic->setChecked(true);
        panel.analyzeIfReady(); // recovered event may not get a new AI request
        QCOMPARE(requests,1);
        // Restored suggestions are historical text only, never re-queued.
        ui::InsightPanel reopened(config,[]{return true;},[](int){});
        auto *history=reopened.findChild<QListWidget *>("insightEvents");
        QCOMPARE(history->count(),3);
        QVERIFY(history->item(2)->text().contains("历史") && history->item(2)->text().contains("检查进程占用"));
        reopened.analyzeIfReady();
        QCOMPARE(requests,1);
    }
};
QTEST_MAIN(InsightTest)
#include "tst_insights.moc"
