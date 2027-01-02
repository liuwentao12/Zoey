#include "core/voiceservice.h"
#include <QtTest>
#include <QFile>
#include <QTemporaryDir>
#include <QSettings>

using namespace zoey;

namespace {
QString executable(const QString &file,const QByteArray &body)
{
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write("#!/bin/sh\n"+body)<0) return {};
    out.close();
    if (!out.setPermissions(QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)) return {};
    return file;
}
}

class VoiceTest : public QObject {
    Q_OBJECT
private slots:
    void settings() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,folder.path());
        QCoreApplication::setOrganizationName("VoiceSettingsTest");
        VoiceConfig c;
        c.model=folder.filePath("model.bin");
        c.recordDevice="plughw:CARD=test,DEV=0";
        c.language="en";
        c.voice="en-us";
        QVERIFY(c.save());
        auto stored=VoiceConfig::environment();
        QCOMPARE(stored.model,c.model);
        QCOMPARE(stored.recordDevice,c.recordDevice);
        QCOMPARE(stored.language,c.language);
        QCOMPARE(stored.voice,c.voice);
        qputenv("ZOEY_RECORD_DEVICE","override");
        QCOMPARE(VoiceConfig::environment().recordDevice,QString("override"));
        qunsetenv("ZOEY_RECORD_DEVICE");
        QCOMPARE(VoiceConfig::environment().recordDevice,c.recordDevice);
        QVERIFY(stored.readiness().contains("模型"));
        VoiceService voice(VoiceConfig{});
        QVERIFY(voice.configure(c));
        QCOMPARE(voice.config().recordDevice,c.recordDevice);
    }
    void roundTrip() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto model=folder.filePath("model.bin");
        QFile f(model);
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("fixture"); f.close();
        VoiceConfig c;
        c.model=model;
        c.recordDevice="fixture:0";
        c.recorder=executable(folder.filePath("record"),
            "[ \"$1\" = -D ] && [ \"$2\" = fixture:0 ] || exit 2\ndd if=/dev/zero bs=16000 count=2 2>/dev/null\n");
        c.recognizer=executable(folder.filePath("recognize"),
            "while [ $# -gt 0 ]; do case \"$1\" in -f) wav=$2; shift 2;; -of) out=$2; shift 2;; *) shift;; esac; done\n"
            "[ \"$(head -c 4 \"$wav\")\" = RIFF ] || exit 2\n"
            "printf '本地语音测试\\n' > \"$out.txt\"\n");
        c.synthesizer=executable(folder.filePath("speak"),"cat > '"+folder.filePath("spoken").toUtf8()+"'\n");
        QVERIFY(!c.recorder.isEmpty() && !c.recognizer.isEmpty() && !c.synthesizer.isEmpty());
        VoiceService voice(c);
        QSignalSpy transcript(&voice,&VoiceService::transcriptReady);
        voice.record();
        QTRY_COMPARE_WITH_TIMEOUT(transcript.count(),1,5000);
        QCOMPARE(transcript.first().first().toString(),QString("本地语音测试"));
        QCOMPARE(voice.mode(),VoiceService::Mode::Idle);
        QObject chat,rule;
        QSignalSpy directed(&voice,&VoiceService::transcriptReadyFor);
        voice.recordFor(&rule);
        QCOMPARE(voice.owner(),&rule);
        voice.recordFor(&chat); // concurrent request cannot steal the recording
        QCOMPARE(voice.owner(),&rule);
        QTRY_COMPARE_WITH_TIMEOUT(directed.count(),1,5000);
        QCOMPARE(directed.first().at(0).value<QObject *>(),&rule);
        QCOMPARE(transcript.count(),1); // no undirected transcript
        QCOMPARE(voice.owner(),static_cast<QObject *>(nullptr));
        voice.speak("本地回答");
        QTRY_COMPARE_WITH_TIMEOUT(voice.mode(),VoiceService::Mode::Idle,5000);
        QFile spoken(folder.filePath("spoken"));
        QVERIFY(spoken.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(spoken.readAll()).trimmed(),QString("本地回答"));
        QVERIFY(voice.status().contains("朗读完成"));

        const auto captured=folder.filePath("captured");
        c.recorder=executable(folder.filePath("manual-record"),
            "dd if=/dev/zero bs=16000 count=2 2>/dev/null\ntouch '"+captured.toUtf8()+"'\nexec sleep 10\n");
        VoiceService stopped(c);
        QSignalSpy early(&stopped,&VoiceService::transcriptReady);
        stopped.record();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(captured),3000);
        stopped.stopRecording();
        QTRY_COMPARE_WITH_TIMEOUT(early.count(),1,5000);
        QCOMPARE(stopped.mode(),VoiceService::Mode::Idle);

        c.recorder=executable(folder.filePath("slow-record"),"exec sleep 10\n");
        VoiceService cancelled(c);
        QSignalSpy noTranscript(&cancelled,&VoiceService::transcriptReady);
        cancelled.record();
        QVERIFY(!cancelled.configure(VoiceConfig{}));
        cancelled.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(cancelled.mode(),VoiceService::Mode::Idle,5000);
        QCOMPARE(noTranscript.count(),0);
        QVERIFY(cancelled.status().contains("取消"));
        QSignalSpy owned(&cancelled,&VoiceService::transcriptReadyFor);
        auto *owner=new QObject;
        cancelled.recordFor(owner);
        QCOMPARE(cancelled.owner(),owner);
        delete owner;
        QTRY_COMPARE_WITH_TIMEOUT(cancelled.mode(),VoiceService::Mode::Idle,5000);
        QCOMPARE(owned.count(),0);
        QCOMPARE(noTranscript.count(),0);
    }

    void microphoneOnly() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        VoiceConfig c;
        c.model="/no/voice/model";
        c.recognizer="/no/recognizer";
        c.recorder=executable(dir.filePath("record"),"dd if=/dev/zero bs=16000 count=2 2>/dev/null\nprintf '\\000\\100'\n");
        VoiceService voice(c);
        QSignalSpy transcript(&voice,&VoiceService::transcriptReady);
        QSignalSpy directed(&voice,&VoiceService::transcriptReadyFor);
        voice.testMicrophone();
        QTRY_COMPARE_WITH_TIMEOUT(voice.mode(),VoiceService::Mode::Idle,5000);
        QVERIFY(voice.status().contains("麦克风测试完成"));
        QVERIFY(voice.diagnostics().contains("峰值：50%"));
        QCOMPARE(transcript.count(),0);
        QCOMPARE(directed.count(),0);
        c.recorder=executable(dir.filePath("silent"),"dd if=/dev/zero bs=16000 count=2 2>/dev/null\n");
        QVERIFY(voice.configure(c));
        voice.testMicrophone();
        QTRY_COMPARE_WITH_TIMEOUT(voice.mode(),VoiceService::Mode::Idle,5000);
        QVERIFY(voice.status().contains("全零"));
        QVERIFY(voice.diagnostics().contains("峰值：0%"));
        c.recorder=executable(dir.filePath("short"),"printf '\\000\\100'\n");
        QVERIFY(voice.configure(c));
        voice.testMicrophone();
        QTRY_COMPARE_WITH_TIMEOUT(voice.mode(),VoiceService::Mode::Idle,5000);
        QVERIFY(voice.status().contains("过短"));
        QCOMPARE(transcript.count(),0);
        // Ordinary record still requires a model; probe must not weaken that gate.
        voice.record();
        QVERIFY(voice.status().contains("模型"));
    }

    void stageDiagnostics() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        VoiceConfig c;
        c.model=dir.filePath("model.bin");
        QFile f(c.model);
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("fixture"); f.close();
        c.recorder=executable(dir.filePath("record"),"dd if=/dev/zero bs=16000 count=2 2>/dev/null\n");
        c.recognizer=executable(dir.filePath("asr"),"exit 7\n");
        c.synthesizer=executable(dir.filePath("tts"),"cat >/dev/null\n");
        VoiceService voice(c);
        QVERIFY(voice.diagnostics().isEmpty());
        voice.record();
        QTRY_COMPARE_WITH_TIMEOUT(voice.mode(),VoiceService::Mode::Idle,5000);
        QVERIFY(voice.diagnostics().contains("采样音频：1000 ms"));
        QVERIFY(voice.diagnostics().contains("识别耗时："));
        QVERIFY(voice.diagnostics().contains("识别退出码：7"));
        voice.speak("本地测试");
        QTRY_COMPARE_WITH_TIMEOUT(voice.mode(),VoiceService::Mode::Idle,5000);
        QVERIFY(voice.diagnostics().contains("朗读耗时："));
        QVERIFY(voice.diagnostics().contains("朗读退出码：0"));
        QVERIFY(!voice.diagnostics().contains("采样音频"));
        QVERIFY(!voice.diagnostics().contains("本地测试"));
        c.recorder=executable(dir.filePath("bad-record"),"exit 9\n");
        QVERIFY(voice.configure(c));
        QVERIFY(voice.diagnostics().isEmpty());
        voice.record();
        QTRY_COMPARE_WITH_TIMEOUT(voice.mode(),VoiceService::Mode::Idle,5000);
        QVERIFY(voice.diagnostics().contains("录音退出码：9"));
        QVERIFY(!voice.diagnostics().contains("识别耗时"));
    }

    void missingModel() {
        VoiceConfig c;
        c.model="/no/such/zoey/model.bin";
        VoiceService voice(c);
        QSignalSpy transcript(&voice,&VoiceService::transcriptReady);
        voice.record();
        QCOMPARE(voice.mode(),VoiceService::Mode::Idle);
        QCOMPARE(transcript.count(),0);
        QVERIFY(voice.status().contains("模型"));
    }
};

QTEST_GUILESS_MAIN(VoiceTest)
#include "tst_voice.moc"
