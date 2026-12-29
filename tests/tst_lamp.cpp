#include "devices/lamp.h"
#include <QtTest>

class LampTest : public QObject {
    Q_OBJECT
private slots:
    void roundTrip() {
        zoey::Lamp lamp;
        QSignalSpy results(&lamp,&zoey::Lamp::result);
        QVERIFY(!lamp.available());
        QTRY_VERIFY_WITH_TIMEOUT(lamp.available(),10000);
        for (bool target : {true,false}) {
            lamp.request(target);
            QVERIFY(!lamp.available());
            QTRY_COMPARE_WITH_TIMEOUT(results.count(),1,6000);
            QVERIFY(results.takeFirst().first().toBool());
            QCOMPARE(lamp.powered(),target);
            if (target) {
                lamp.request(true); // The test node sends a mismatched ID only.
                QTRY_COMPARE_WITH_TIMEOUT(results.count(),1,6000);
                const auto result=results.takeFirst();
                QVERIFY(!result.first().toBool());
                QVERIFY(result.last().toString().contains("超时"));
            }
        }
    }
};
QTEST_GUILESS_MAIN(LampTest)
#include "tst_lamp.moc"
