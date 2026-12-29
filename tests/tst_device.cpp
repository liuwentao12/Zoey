#include "devices/device.h"
#include <QtTest>

class DeviceTest : public QObject {
    Q_OBJECT
private slots:
    void validId() {
        const QList<QByteArray> expected{"node-02", "node-01"};
        QCOMPARE(zoey::Device::parseIds("node-02,node-01"), expected);
        for (const char *ids : {"a,a", "a,", ",b", "a,+", "a, b", "a,,b"})
            QVERIFY(zoey::Device::parseIds(ids).isEmpty());
        QVERIFY(zoey::Device::parseIds("a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p,q").isEmpty());
        QVERIFY(zoey::Device::validId("Node_01-a"));
        QVERIFY(zoey::Device::validId(QByteArray(32, 'a')));
        QVERIFY(!zoey::Device::validId(QByteArray(33, 'a')));
        for (const char *id : {"", "a/b", "+", "#", "two words", "abc\n"})
            QVERIFY(!zoey::Device::validId(id));
    }
    void roundTrip() {
        zoey::Device device;
        QSignalSpy results(&device,&zoey::Device::result);
        QVERIFY(!device.available());
        QTRY_VERIFY_WITH_TIMEOUT(device.available(),10000);
        for (bool target : {true,false}) {
            device.request(target);
            QVERIFY(!device.available());
            QTRY_COMPARE_WITH_TIMEOUT(results.count(),1,6000);
            QVERIFY(results.takeFirst().first().toBool());
            QCOMPARE(device.powered(),target);
            if (target) {
                device.request(true); // The test node sends a mismatched ID only.
                QTRY_COMPARE_WITH_TIMEOUT(results.count(),1,6000);
                const auto result=results.takeFirst();
                QVERIFY(!result.first().toBool());
                QVERIFY(result.last().toString().contains("超时"));
            }
        }
    }
};
QTEST_GUILESS_MAIN(DeviceTest)
#include "tst_device.moc"
