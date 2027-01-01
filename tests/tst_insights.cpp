#include "ui/insightpanel.h"
#include "core/insightevidence.h"
#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QMessageBox>
#include <QRegularExpression>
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

    void recurrence() {
        const QDateTime now(QDate(2027,1,2),QTime(8,0),Qt::UTC);
        const insight::Record primary{now,"异常 · a",false,"device:a","current","raise",-1};
        QList<insight::Record> rows{
            {now.addSecs(-3600),"异常 · a",true,"device:a","past","raise",2000},
            {now.addSecs(-3598),"恢复 · a",true,"device:a","past","recover",2000},
            {now.addSecs(-3600),"DUPLICATE",true,"device:a","past","raise",2000},
            {now.addSecs(-120),"OTHER",false,"device:b","other","raise",-1},
            {now.addSecs(-90000),"OLD",true,"device:a","old","raise",-1},
            {now.addSecs(1),"FUTURE",false,"device:a","future","raise",-1},
            {now.addSecs(-20),"LEGACY",true}
        };
        const auto text=insight::recurrence(primary,rows);
        QVERIFY(text.contains("2 次") && text.contains("含本次") && text.contains("保留记录"));
        QVERIFY(text.contains("2.0 秒") && text.contains("历史"));
        QVERIFY(!text.contains("OTHER") && !text.contains("OLD") && !text.contains("FUTURE"));
        QVERIFY(insight::recurrence({now,"LEGACY",true},rows).isEmpty());
        QVERIFY(insight::snapshot(primary,rows,Telemetry{},QDateTime{},now).contains("2 次"));
    }

    void evidenceSnapshot() {
        const QDateTime now(QDate(2027,1,2),QTime(8,0),Qt::UTC);
        const insight::Record primary{now.addSecs(-20),"异常 · primary",false};
        QList<insight::Record> related{
            {now.addSecs(-1),"设备已恢复",false},
            {now.addSecs(-5),"上轮事件",true},
            {now.addSecs(-400),"OLD_SENTINEL",false},
            {now.addSecs(1),"FUTURE_SENTINEL",false}
        };
        Telemetry sample;
        sample.memoryPercent=87;
        sample.diskPercent=101;
        const auto text=insight::snapshot(primary,related,sample,now.addSecs(-2),now);
        QVERIFY(text.contains("primary") && text.contains("设备已恢复"));
        QVERIFY(text.contains("历史") && text.contains("上轮事件"));
        QVERIFY(text.contains("87.0%"));
        QVERIFY(!text.contains("101.0%"));
        QVERIFY(!text.contains("OLD_SENTINEL") && !text.contains("FUTURE_SENTINEL"));
        QVERIFY(insight::snapshot(primary,related,sample,now.addSecs(-11),now).contains("采样过期"));
        QVERIFY(insight::snapshot(primary,related,sample,now.addSecs(1),now).contains("采样过期"));
        QList<insight::Record> many;
        for (int i=0;i<7;++i) many.append({now.addSecs(-i-1),QString("event-%1").arg(i),false});
        const auto bounded=insight::snapshot(primary,many,sample,now,now);
        QVERIFY(bounded.contains("event-4") && !bounded.contains("event-5") && !bounded.contains("event-6"));
    }
    void episodes() {
        QTemporaryDir settings;
        QVERIFY(settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
        QCoreApplication::setOrganizationName("InsightEpisodeTest");
        ModelConfig config;
        int active=0;
        {
            ui::InsightPanel panel(config,[]{return false;},[&](int n){active=n;});
            auto *list=panel.findChild<QListWidget *>("insightEvents");
            panel.observeDevice("node",true);
            panel.observeDevice("node",false);
            QCOMPARE(active,1);
            QVERIFY(list->item(0)->text().contains("当前活动"));
            QTest::qWait(1100);
            panel.observeDevice("node",true);
            QCOMPARE(active,0);
            QCOMPARE(list->count(),2);
            QVERIFY(list->item(0)->text().contains(QRegularExpression("观察持续 [1-9][0-9]*\\.[0-9] 秒")));
            QVERIFY(list->item(1)->text().contains("已恢复"));
            QVERIFY(list->item(1)->text().contains(QRegularExpression("观察持续 [1-9][0-9]*\\.[0-9] 秒")));
            panel.observeDevice("node",false);
            QCOMPARE(active,1);
            QCOMPARE(list->count(),3);
            QVERIFY(list->item(0)->text().contains("当前活动"));
            QVERIFY(list->item(2)->text().contains("已恢复"));
            list->setCurrentRow(0);
            auto *details=panel.findChild<QPushButton *>("insightEvidence");
            QVERIFY(details && details->isEnabled());
            QTimer::singleShot(100,[] {
                auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QVERIFY(dialog->text().contains("2 次") && dialog->text().contains("保留记录"));
                dialog->button(QMessageBox::Ok)->click();
            });
            details->click();
            QSettings saved;
            QString key;
            for (const auto &k:saved.allKeys()) if (k.startsWith("insights/history/v1/")) key=k;
            QVERIFY(!key.isEmpty());
            const auto rows=saved.value(key).toList();
            QCOMPARE(rows.size(),3);
            const auto latest=rows.at(0).toMap(), recovery=rows.at(1).toMap(), original=rows.at(2).toMap();
            QVERIFY(!original.value("episode").toString().isEmpty());
            QCOMPARE(recovery.value("episode"),original.value("episode"));
            QVERIFY(latest.value("episode")!=original.value("episode"));
            QCOMPARE(recovery.value("durationMs"),original.value("durationMs"));
            QVERIFY(original.value("durationMs").toLongLong()>=1000);
        }
        ui::InsightPanel panel(config,[]{return false;},[&](int n){active=n;});
        auto *list=panel.findChild<QListWidget *>("insightEvents");
        QCOMPARE(active,0);
        QCOMPARE(list->count(),3);
        QVERIFY(list->item(0)->text().contains("历史") && list->item(0)->text().contains("未记录恢复"));
        QVERIFY(!list->item(0)->text().contains("当前活动"));
        QVERIFY(list->item(2)->text().contains("已恢复") && list->item(2)->text().contains(QRegularExpression("观察持续 [1-9][0-9]*\\.[0-9] 秒")));
        panel.observeDevice("node",false);
        QCOMPARE(active,0);
        QCOMPARE(list->count(),3);
        panel.observeDevice("node",true);
        panel.observeDevice("node",false);
        QCOMPARE(active,1);
        QCOMPARE(list->count(),4);
        QVERIFY(list->item(0)->text().contains("当前活动"));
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

    void manualAnalysis() {
        QTemporaryDir settings;
        QVERIFY(settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
        QCoreApplication::setOrganizationName("InsightManualTest");
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        int requests=0;
        QJsonObject observed;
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
                const auto msg=QJsonObject{{"content","检查连接状态"}};
                const auto choice=QJsonObject{{"message",msg}};
                const auto body=requests==1?QByteArray("{\"error\":\"fixture failure\"}"):
                    QJsonDocument(QJsonObject{{"choices",QJsonArray{choice}}}).toJson();
                socket->write(QByteArray(requests==1?"HTTP/1.1 500 Internal Server Error\r\n":"HTTP/1.1 200 OK\r\n")+
                    "Content-Type: application/json\r\nConnection: close\r\nContent-Length: "+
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
        auto *list=panel.findChild<QListWidget *>("insightEvents");
        auto *automatic=panel.findChild<QCheckBox *>("insightAutoAnalysis");
        auto *manual=panel.findChild<QPushButton *>("insightManualAnalysis");
        QVERIFY(list && automatic && manual);
        automatic->setChecked(false);
        panel.observeDevice("manual-node",true);
        panel.observeDevice("manual-node",false);
        QCOMPARE(active,1);
        list->setCurrentRow(0);
        QVERIFY(!manual->isEnabled()); // busy
        idle=true;
        config.runtime->ready=false;
        panel.analyzeIfReady();
        QVERIFY(!manual->isEnabled()); // no model
        config.runtime->ready=true;
        panel.analyzeIfReady();
        QVERIFY(manual->isEnabled());
        QCOMPARE(requests,0);
        manual->click();
        QVERIFY(!manual->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(list->item(0)->text().contains("分析失败"),4000);
        QCOMPARE(requests,1);
        QVERIFY(manual->isEnabled());
        manual->click();
        QTRY_VERIFY_WITH_TIMEOUT(list->item(0)->text().contains("检查连接状态"),4000);
        QCOMPARE(requests,2);
        QVERIFY(!observed.contains("tools"));
        QVERIFY(!manual->isEnabled());
        automatic->setChecked(true);
        panel.analyzeIfReady();
        QCOMPARE(requests,2); // manual request removed same event from automatic queue
        panel.observeDevice("manual-node",true);
        list->setCurrentRow(1);
        QVERIFY(!manual->isEnabled()); // resolved
        ui::InsightPanel reopened(config,[]{return true;},[](int){});
        auto *history=reopened.findChild<QListWidget *>("insightEvents");
        history->setCurrentRow(1);
        QVERIFY(!reopened.findChild<QPushButton *>("insightManualAnalysis")->isEnabled());
        QCOMPARE(requests,2);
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
        sample.memoryPercent=87; // fresh reading differs from original alert, not a recovery
        panel.observe(sample);
        idle=true;
        panel.analyzeIfReady();
        QTRY_VERIFY_WITH_TIMEOUT(list->item(0)->text().contains("检查进程占用"),4000);
        QCOMPARE(requests,1);
        QVERIFY(!observed.contains("tools"));
        QVERIFY(QJsonDocument(observed).toJson().contains("95"));
        const auto sent=observed.value("messages").toArray().first().toObject().value("content").toString();
        QVERIFY(sent.contains("87.0%") && sent.contains("95.0%"));
        auto *details=panel.findChild<QPushButton *>("insightEvidence");
        QVERIFY(details);
        list->setCurrentRow(0);
        QVERIFY(details->isEnabled());
        QTimer::singleShot(100,[] {
            auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QVERIFY(dialog->text().contains("87.0%") && dialog->text().contains("95.0%"));
            dialog->button(QMessageBox::Ok)->click();
        });
        details->click();
        QCOMPARE(requests,1);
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
        history->setCurrentRow(2);
        auto *restoredDetails=reopened.findChild<QPushButton *>("insightEvidence");
        QVERIFY(restoredDetails && restoredDetails->isEnabled());
        QTimer::singleShot(100,[] {
            auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QVERIFY(dialog->text().contains("87.0%") && dialog->text().contains("95.0%"));
            dialog->button(QMessageBox::Ok)->click();
        });
        restoredDetails->click();
        reopened.analyzeIfReady();
        QCOMPARE(requests,1);
    }
};
QTEST_MAIN(InsightTest)
#include "tst_insights.moc"
