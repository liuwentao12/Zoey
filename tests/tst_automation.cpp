#include "devices/automation.h"
#include <QtTest>

using namespace zoey;

class RuleTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder;
private slots:
    void initTestCase() {
        QVERIFY(folder.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,folder.path());
        QCoreApplication::setOrganizationName("Tests");
    }
    void guards() {
        Rule daily{QTime(9,1),{},true,"a",true,true,{}};
        QDateTime now(QDate(2027,2,1),QTime(9,1,21));
        QVERIFY(daily.due(now));
        QVERIFY(!daily.due(now.addSecs(60)));
        daily.lastRun=now.date();
        QVERIFY(!daily.due(now));
        QVERIFY(daily.due(now.addDays(1)));
        QVERIFY(!canEnable({daily},daily));
        Rule ab{QTime(),"a",true,"b",false,true,{}};
        Rule bc{QTime(),"b",false,"c",true,true,{}};
        Rule ca{QTime(),"c",true,"a",true,true,{}};
        QVERIFY(canEnable({ab},bc));
        QVERIFY(!canEnable({ab,bc},ca));
        QVERIFY(!ab.valid({"a"}));
        ab.target="a";
        QVERIFY(!ab.valid({"a"}));
    }
    void fanoutGuards() {
        Rule fan{QTime(), "a", true, "b", true, false, {}};
        fan.additionalActions.append({"c", false});
        QVERIFY(fan.valid({"a","b","c","d"}));
        QCOMPARE(fan.actions().size(),2);
        QVERIFY(fan.summary().contains("关闭 c"));
        Rule duplicate=fan;
        duplicate.additionalActions.append({"b",false});
        QVERIFY(!duplicate.valid({"a","b","c"}));
        duplicate=fan;
        duplicate.additionalActions.append({"a",true});
        QVERIFY(!duplicate.valid({"a","b","c"}));
        QVERIFY(!fan.valid({"a","b"}));
        Rule conflict{QTime(),"a",true,"c",true,true,{}};
        QVERIFY(!canEnable({conflict},fan));
        fan.enabled=true;
        QVERIFY(!canEnable({fan},conflict));
        Rule cycle{QTime(),"c",true,"a",true,true,{}};
        QVERIFY(!canEnable({fan},cycle));
        QVERIFY(!canEnable({cycle},fan));
    }
    void compoundLinked() {
        Device a(QByteArray("alpha")), b(QByteArray("beta")), c(QByteArray("gamma"));
        QTRY_VERIFY_WITH_TIMEOUT(a.available() && b.available() && c.available(),10000);
        QStringList events;
        const QList<Device *> nodes{&a,&b,&c};
        Rule r{QTime(),"alpha",true,"beta",true,false,{}};
        r.additionalConditions.append({"gamma",true});
        QVERIFY(r.valid({"alpha","beta","gamma"}));
        Rule invalid=r;
        invalid.additionalConditions.append({"gamma",false});
        QVERIFY(!invalid.valid({"alpha","beta","gamma"}));
        invalid=r;
        invalid.additionalConditions.append({"alpha",true});
        QVERIFY(!invalid.valid({"alpha","beta","gamma"}));
        {
            Automation engine(nodes,"compound",[&](QString s){events.append(s);},this);
            QVERIFY(engine.add(r));
            QVERIFY(engine.toggle(0));
        }
        Automation engine(nodes,"compound",[&](QString s){events.append(s);},this);
        QCOMPARE(engine.items().first().additionalConditions.size(),1);
        QVERIFY(engine.items().first().enabled);
        a.request(true);
        QTRY_VERIFY(a.powered() && a.available());
        QVERIFY(events.join("\n").contains("gamma"));
        QVERIFY(events.join("\n").contains("条件未满足"));
        QVERIFY(!b.powered());
        const auto count=events.size();
        c.request(true);
        QTRY_VERIFY(c.powered() && c.available());
        QCOMPARE(events.size(),count); // guard is not a trigger
        QVERIFY(!b.powered());
        a.request(false);
        QTRY_VERIFY(!a.powered() && a.available());
        a.request(true);
        QTRY_VERIFY_WITH_TIMEOUT(b.powered() && b.available(),7000);
        QVERIFY(events.join("\n").contains("beta · 节点确认已开启"));
    }
    void fanoutLinked() {
        Device a(QByteArray("alpha")), b(QByteArray("beta")), c(QByteArray("gamma"));
        QTRY_VERIFY_WITH_TIMEOUT(a.available() && b.available() && c.available(),10000);
        QStringList events;
        const QList<Device *> nodes{&a,&b,&c};
        {
            Automation engine(nodes,"fanout",[&](QString s){events.append(s);},this);
            Rule r{QTime(),"alpha",true,"beta",true,false,{}};
            r.additionalActions.append({"gamma",true});
            QVERIFY(engine.add(r));
            QVERIFY(engine.toggle(0));
        }
        Automation restored(nodes,"fanout",[&](QString s){events.append(s);},this);
        QCOMPARE(restored.items().size(),1);
        QVERIFY(restored.items().first().enabled);
        QCOMPARE(restored.items().first().actions().size(),2);
        QVERIFY(!b.powered() && !c.powered());
        const auto before=events.size();
        const auto persisted=QSettings().value("fanout");
        const auto blocked=restored.preview(restored.items().first(),0);
        QVERIFY(blocked.join("\n").contains("条件未满足"));
        QCOMPARE(events.size(),before);
        QCOMPARE(QSettings().value("fanout"),persisted);
        Rule timed{QTime(9,30),{},true,"beta",true,false,{}};
        timed.additionalActions.append({"gamma",false});
        const auto assessment=restored.preview(timed);
        QVERIFY(assessment.join("\n").contains("beta · 若触发将请求开启"));
        QVERIFY(assessment.join("\n").contains("gamma · 已是目标状态"));
        QVERIFY(!b.powered() && !c.powered());
        QCOMPARE(events.size(),before);
        QCOMPARE(QSettings().value("fanout"),persisted);
        a.request(true);
        QTRY_VERIFY_WITH_TIMEOUT(b.powered() && b.available() && c.powered() && c.available(),7000);
        QVERIFY(events.join("\n").contains("beta · 节点确认已开启"));
        QVERIFY(events.join("\n").contains("gamma · 节点确认已开启"));
        // A no-op output must not suppress the remaining action.
        QVERIFY(restored.toggle(0));
        Rule next{QTime(),"alpha",false,"beta",true,false,{}};
        next.additionalActions.append({"gamma",false});
        QVERIFY(restored.add(next));
        QVERIFY(restored.toggle(1));
        a.request(false);
        QTRY_VERIFY_WITH_TIMEOUT(!c.powered() && c.available(),7000);
        QVERIFY(b.powered());
        QVERIFY(events.join("\n").contains("beta · 已是目标状态"));
        QVERIFY(events.join("\n").contains("gamma · 节点确认已关闭"));
    }
    void linked() {
        Device a(QByteArray("alpha")), b(QByteArray("beta"));
        QTRY_VERIFY_WITH_TIMEOUT(a.available() && b.available(),10000);
        QVERIFY(!a.powered() && !b.powered());
        QStringList events;
        auto report = [&](const QString &s){events.append(s);};
        const QList<Device *> nodes{&a,&b};
        const QDateTime now(QDate(2090,10,10),QTime::currentTime().addSecs(3600));
        {
            Automation engine(nodes,"test",report,this);
            QVERIFY(engine.add({QTime(),"alpha",true,"beta",true,false,{}}));
            QVERIFY(!engine.items().first().enabled);
            Rule edited=engine.items().first();
            edited.turnOn=false;
            edited.enabled=true; // replacement cannot enable a rule
            edited.lastRun=QDate(2090,1,1);
            QVERIFY(engine.replaceDisabled(0,edited));
            QVERIFY(!engine.items().first().enabled && !engine.items().first().turnOn);
            QVERIFY(!engine.items().first().lastRun.isValid());
            edited.turnOn=true;
            QVERIFY(engine.replaceDisabled(0,edited));
            QVERIFY(engine.toggle(0));
            QVERIFY(!engine.replaceDisabled(0,edited));
            QVERIFY(engine.add({now.time(),"alpha",true,"beta",false,false,{}}));
            QVERIFY(engine.toggle(1));
            QVERIFY(engine.add({QTime(),"beta",true,"alpha",true,false,{}}));
            QVERIFY(!engine.toggle(2));
            engine.remove(2);
            engine.tick(now);
            QVERIFY(events.last().contains("条件未满足"));
            QSignalSpy receipts(&b,&Device::result);
            a.request(true);
            QTRY_VERIFY_WITH_TIMEOUT(b.powered() && b.available(),7000);
            QCOMPARE(receipts.count(),1);
            QVERIFY(receipts.first().first().toBool());
            QVERIFY(events.last().contains("确认"));
        }
        Automation restored(nodes,"test",report,this);
        QCOMPARE(restored.items().size(),2);
        QVERIFY(restored.items().first().enabled);
        const auto before = events.size();
        restored.tick(now);
        QCOMPARE(events.size(),before);
        restored.tick(now.addDays(1));
        QTRY_VERIFY_WITH_TIMEOUT(!b.powered() && b.available(),7000);
        QVERIFY(restored.toggle(0));
        QVERIFY(!restored.items().first().enabled);
    }
};
QTEST_GUILESS_MAIN(RuleTest)
#include "tst_automation.moc"
