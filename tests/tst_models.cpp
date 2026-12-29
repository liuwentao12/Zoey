#include "ai/modelservice.h"
#include <QtTest>
#include <QTcpServer>

class Models : public QObject {
    Q_OBJECT
private slots:
    void switchModels() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
        QCoreApplication::setOrganizationName("TestZoey");
        zoey::ModelConfig config;
        config.llamaDirectory = config.folder = dir.path();
        config.healthRetryIntervalMs = 50;
        QTcpServer port;
        QVERIFY(port.listen(QHostAddress::LocalHost));
        config.port = port.serverPort();
        port.close();
        for (QString name : {"a.gguf","b.gguf","broken.gguf","mmproj-demo.gguf"}) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(name=="broken.gguf" ? "html" : "GGUF");
        }
        QCOMPARE(config.files().size(),2);
        QVERIFY(QDir(dir.path()).mkpath("build/bin"));
        QFile server(dir.filePath("build/bin/llama-server"));
        QVERIFY(server.open(QIODevice::WriteOnly));
        server.write(R"py(#!/usr/bin/python3
import sys, json, http.server
args = sys.argv
router = '--models-dir' in args
active = ''
class H(http.server.BaseHTTPRequestHandler):
 def send(self, body):
  self.send_response(200)
  self.end_headers()
  self.wfile.write(json.dumps(body).encode())
 def do_GET(self):
  self.send({'data':[{'id':i,'status':{'value':'loaded' if active==i else 'unloaded'}} for i in ['a','b']]} if router else {})
 def do_POST(self):
  global active
  active = json.loads(self.rfile.read(int(self.headers['Content-Length'])))['model']
  self.send({'success':True})
http.server.HTTPServer(('127.0.0.1',int(args[args.index('--port')+1])),H).serve_forever()
)py");
        server.close();
        QVERIFY(server.setPermissions(QFile::ReadOwner|QFile::ExeOwner|QFile::WriteOwner));
        zoey::ModelService service(config);
        service.select("broken.gguf");
        QCOMPARE(service.pid(),qint64(0));
        service.select("a.gguf");
        QTRY_VERIFY(config.runtime->ready);
        QCOMPARE(config.runtime->id,QString("a"));
        auto pid = service.pid();
        service.select("b.gguf");
        QTRY_VERIFY(config.runtime->ready);
        QCOMPARE(service.pid(),pid);
        QCOMPARE(config.runtime->id,QString("b"));
        QCOMPARE(QSettings().value("models/last").toString(),QString("b.gguf"));
        service.unload();
        QTRY_VERIFY(!service.isSwitching());
        QVERIFY(!config.runtime->ready);
        qputenv("ZOEY_NO_ROUTER","1");
        service.start();
        QTRY_VERIFY(config.runtime->ready);
        QCOMPARE(config.runtime->id,QString("b.gguf"));
    }
};
QTEST_GUILESS_MAIN(Models)
#include "tst_models.moc"
