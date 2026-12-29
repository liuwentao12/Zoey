#include "devices/device.h"
#include <QtTest>
#include "devices/directory.h"
#include <QTemporaryDir>

class DeviceTest : public QObject {
    Q_OBJECT
private slots:
    void directoryPersistence() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path = folder.filePath("nodes.db");
        const QByteArray topic = "zoey/v1/alpha/capabilities";
        {
            zoey::Directory d(path, "broker-a");
            QVERIFY(d.persistent());
            d.observe("zoey/v1/+/capabilities", "state");
            d.observe("zoey/v1/alpha/state", "state");
            d.observe(topic, "unknown");
            QVERIFY(d.entries().isEmpty());
            QSignalSpy changes(&d, &zoey::Directory::changed);
            d.observe(topic, "state,switch");
            d.observe(topic, "state,switch");
            QCOMPARE(changes.count(), 1);
            d.observe(topic, "state");
            QVERIFY(d.entries().value("alpha").fresh());
            QCOMPARE(d.entries().size(), 1);
            QVERIFY(d.persistent());
        }
        zoey::Directory reopened(path, "broker-a");
        QCOMPARE(reopened.entries().value("alpha").capabilities, QByteArray("state"));
        QVERIFY(!reopened.entries().value("alpha").fresh());
        zoey::Directory other(path, "broker-b");
        QVERIFY(other.entries().isEmpty());
        zoey::Directory failed(folder.path(), "broker-a");
        QVERIFY(!failed.persistent());
        failed.observe(topic, "state");
        QCOMPARE(failed.entries().size(), 1);
    }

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
