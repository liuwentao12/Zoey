#include "core/archive.h"
#include "ui/markdown.h"
#include "ui/voicesetup.h"
#include <QTemporaryDir>
#include <QSettings>
#include <QCheckBox>
#include <QClipboard>
#include <QListWidget>
#include "core/appcontroller.h"
#include "ui/mainwindow.h"

#include <QLabel>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include "devices/device.h"
#include "ai/modelservice.h"
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QDialog>
#include <QSignalSpy>
#include <QtTest>
#include <cstring>
#include <new>

class MainWindowTest : public QObject
{
    Q_OBJECT
    QTemporaryDir settingsDir;

private slots:
    void voiceDevicePicker()
    {
        QTemporaryDir tools;
        QVERIFY(tools.isValid());
        QFile script(tools.filePath("list"));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\n[ \"$1\" = -L ] || exit 7\nprintf 'default\\n    Default device\\nplughw:CARD=fixture,DEV=0\\n    Fixture mic\\n'\n");
        script.close();
        QVERIFY(script.setPermissions(QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        zoey::ui::VoiceDeviceDialog dialog(script.fileName());
        dialog.show();
        auto *list=dialog.findChild<QListWidget *>("voiceDeviceList");
        auto *status=dialog.findChild<QLabel *>("voiceDeviceListStatus");
        auto *use=dialog.findChild<QPushButton *>("voiceDeviceUse");
        QVERIFY(list && status && use);
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),2,5000);
        QVERIFY(!use->isEnabled());
        list->setCurrentRow(1);
        QVERIFY(!use->isEnabled()); // focus/current row alone is not selection
        QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,list->visualItemRect(list->item(1)).center());
        QVERIFY(use->isEnabled());
        use->click();
        QCOMPARE(dialog.result(),int(QDialog::Accepted));
        QCOMPARE(dialog.selectedDevice(),QString("plughw:CARD=fixture,DEV=0"));
        zoey::ui::VoiceDeviceDialog missing("/no/recorder");
        missing.show();
        auto *error=missing.findChild<QLabel *>("voiceDeviceListStatus");
        QVERIFY(error);
        QTRY_VERIFY_WITH_TIMEOUT(error->text().contains("无法"),5000);
    }

    void localVoiceSetupTest()
    {
        QTemporaryDir tools;
        QVERIFY(tools.isValid());
        const auto script=[&](const QString &name,const QByteArray &body) {
            QFile file(tools.filePath(name));
            if (!file.open(QIODevice::WriteOnly) || file.write("#!/bin/sh\n"+body)<0) return QString();
            file.close();
            if (!file.setPermissions(QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)) return QString();
            return file.fileName();
        };
        zoey::VoiceConfig c;
        c.model=tools.filePath("model.bin");
        QFile model(c.model);
        QVERIFY(model.open(QIODevice::WriteOnly)); model.write("fixture"); model.close();
        c.recordDevice="fixture:0";
        c.recorder=script("capture","touch '"+tools.filePath("recorded").toUtf8()+"'\n"
            "[ \"$2\" = fixture:0 ] || exit 2\ndd if=/dev/zero bs=16000 count=2 2>/dev/null\n");
        c.recognizer=script("recognize","while [ $# -gt 0 ]; do if [ \"$1\" = -of ]; then printf '测试文字\\n' > \"$2.txt\"; exit; fi; shift; done; exit 1\n");
        c.synthesizer=script("play","cat > '"+tools.filePath("spoken").toUtf8()+"'\n");
        QVERIFY(!c.recorder.isEmpty() && !c.recognizer.isEmpty() && !c.synthesizer.isEmpty());
        zoey::ui::VoiceSetupDialog dialog(c);
        dialog.show();
        auto *mic=dialog.findChild<QPushButton *>("voiceTestMic");
        QVERIFY(mic);
        auto *record=dialog.findChild<QPushButton *>("voiceTestRecord");
        auto *play=dialog.findChild<QPushButton *>("voiceTestSpeak");
        auto *cancel=dialog.findChild<QPushButton *>("voiceTestCancel");
        auto *result=dialog.findChild<QLabel *>("voiceTestTranscript");
        auto *status=dialog.findChild<QLabel *>("voiceTestStatus");
        auto *diagnostics=dialog.findChild<QLabel *>("voiceTestDiagnostics");
        QVERIFY(diagnostics);
        auto *modelEdit=dialog.findChild<QLineEdit *>("voiceModel");
        auto *recorderEdit=dialog.findChild<QLineEdit *>("voiceRecorder");
        auto *save=dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save);
        QVERIFY(record && play && cancel && result && status && modelEdit && recorderEdit && save);
        QVERIFY(!QFile::exists(tools.filePath("recorded")));
        QVERIFY(!QFile::exists(tools.filePath("spoken")));
        record->click();
        QVERIFY(!save->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(result->text().contains("测试文字"),5000);
        QVERIFY(save->isEnabled());
        QVERIFY(status->text().contains("识别完成"));
        QVERIFY(diagnostics->text().contains("采样音频：1000 ms"));
        QVERIFY(diagnostics->text().contains("识别退出码：0"));
        modelEdit->setText("/no/such/model");
        QVERIFY(!result->text().contains("测试文字"));
        QVERIFY(diagnostics->text().isEmpty());
        record->click();
        QVERIFY(status->text().contains("模型"));
        mic->click();
        QVERIFY(!record->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("麦克风测试完成"),5000);
        QVERIFY(diagnostics->text().contains("峰值：0%"));
        QVERIFY(result->text().isEmpty());
        play->click(); // independent of Whisper or LLM
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("朗读完成"),5000);
        QFile spoken(tools.filePath("spoken"));
        QVERIFY(spoken.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(spoken.readAll()).trimmed(),QString("你好，我是 Zoey。这是本地语音测试。"));
        modelEdit->setText(c.model);
        recorderEdit->setText(script("slow","exec sleep 10\n"));
        record->click();
        QVERIFY(cancel->isEnabled());
        QVERIFY(!modelEdit->isEnabled());
        cancel->click();
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("取消"),5000);
        QVERIFY(modelEdit->isEnabled());
        QVERIFY(!result->text().contains("测试文字"));
    }

    void localVoiceChat()
    {
        QTemporaryDir tools;
        QVERIFY(tools.isValid());
        const auto model=tools.filePath("voice-model.bin");
        QFile f(model);
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("fixture"); f.close();
        const auto script=[&](const QString &name,const QByteArray &body) {
            QFile file(tools.filePath(name));
            if (!file.open(QIODevice::WriteOnly) || file.write("#!/bin/sh\n"+body)<0) return QString();
            file.close();
            if (!file.setPermissions(QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)) return QString();
            return file.fileName();
        };
        const auto recorder=script("record","[ \"$1\" = -D ] && [ \"$2\" = fixture:0 ] || exit 2\ndd if=/dev/zero bs=16000 count=2 2>/dev/null\n");
        const auto recognizer=script("recognize","while [ $# -gt 0 ]; do if [ \"$1\" = -of ]; then printf '你好 Zoey\\n' > \"$2.txt\"; exit; fi; shift; done; exit 1\n");
        const auto synthesizer=script("speak","cat > '"+tools.filePath("spoken").toUtf8()+"'\n");
        QVERIFY(!recorder.isEmpty() && !recognizer.isEmpty() && !synthesizer.isEmpty());
        qputenv("ZOEY_RECORD_COMMAND",recorder.toUtf8());
        qputenv("ZOEY_WHISPER_CLI",recognizer.toUtf8());
        qputenv("ZOEY_WHISPER_MODEL",model.toUtf8());
        qputenv("ZOEY_SPEAK_COMMAND",synthesizer.toUtf8());
        zoey::AppController controller;
        {
            zoey::MainWindow window(controller);
            window.show();
            auto *input=window.findChild<QLineEdit *>("inputEdit");
            auto *send=window.findChild<QPushButton *>("sendButton");
            auto *record=window.findChild<QPushButton *>("voiceRecord");
            auto *speak=window.findChild<QPushButton *>("voiceSpeak");
            auto *status=window.findChild<QLabel *>("voiceStatus");
            auto *setup=window.findChild<QPushButton *>("voiceSetup");
            QVERIFY(input && send && record && speak && status && setup);
            QTimer::singleShot(100,[&] {
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto *device=dialog->findChild<QLineEdit *>("voiceDevice");
                auto *modelField=dialog->findChild<QLineEdit *>("voiceModel");
                QVERIFY(device && modelField);
                QCOMPARE(modelField->text(),model);
                device->setText("fixture:0");
                dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
            });
            setup->click();
            QCOMPARE(QSettings().value("voice/recordDevice").toString(),QString("fixture:0"));
            QSignalSpy requests(&controller,&zoey::AppController::messageRequested);
            QVERIFY(record->isEnabled());
            record->click();
            QTRY_COMPARE_WITH_TIMEOUT(input->text(),QString("你好 Zoey"),5000);
            QCOMPARE(requests.count(),0);  // speech cannot bypass normal explicit Send
            QVERIFY(send->isEnabled());
            send->click();
            QCOMPARE(requests.count(),1);
            controller.handleReply("你好，欢迎使用 Zoey");
            QVERIFY(speak->isEnabled());
            speak->click();
            QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("朗读完成"),5000);
            QFile out(tools.filePath("spoken"));
            QVERIFY(out.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(out.readAll()).trimmed(),QString("你好，欢迎使用 Zoey"));
        }
        qunsetenv("ZOEY_RECORD_COMMAND");
        qunsetenv("ZOEY_WHISPER_CLI");
        qunsetenv("ZOEY_WHISPER_MODEL");
        qunsetenv("ZOEY_SPEAK_COMMAND");
        QSettings().remove("voice");
    }

    void emptyDirectory()
    {
        if (qEnvironmentVariableIsSet("ZOEY_DEVICE_ID") || qEnvironmentVariableIsSet("ZOEY_DEVICE_IDS") ||
            qEnvironmentVariableIsSet("ZOEY_SIMULATED")) QSKIP("requires clean configuration");
        zoey::AppController controller;
        {
            zoey::MainWindow window(controller);
            window.show();
            QVERIFY(window.findChildren<zoey::Device *>().isEmpty());
            auto *overview=window.findChild<QPushButton *>("deviceOverview");
            auto *tabs=window.findChild<QTabWidget *>("deviceTabs");
            auto *input=window.findChild<QLineEdit *>("newDeviceId");
            auto *add=window.findChild<QPushButton *>("addDevice");
            QVERIFY(overview && tabs && input && add);
            overview->click();
            QCOMPARE(tabs->currentIndex(),0);
            input->setText("bad/id");
            add->click();
            QVERIFY(window.findChildren<zoey::Device *>().isEmpty());
            input->setText("test-id");
            add->click();
            QCOMPARE(tabs->count(),3);
            QCOMPARE(window.findChildren<zoey::Device *>().size(),1);
            input->setText("test-id");
            add->click();
            QCOMPARE(tabs->count(),3);
        }
        zoey::MainWindow restored(controller);
        auto *node=restored.findChild<zoey::Device *>();
        QVERIFY(node);
        QCOMPARE(node->id(),QByteArray("test-id"));
    }

    void acceptDiscovered()
    {
        if (!qEnvironmentVariableIsSet("ZOEY_ENROLL_TEST")) QSKIP("requires unconfigured broker");
        zoey::AppController controller;
        zoey::MainWindow window(controller);
        window.show();
        auto *table=window.findChild<QTableWidget *>("discoveredNodes");
        auto *add=window.findChild<QPushButton *>("addDevice");
        auto *overview=window.findChild<QPushButton *>("deviceOverview");
        QVERIFY(table && add && overview);
        overview->click();
        QTRY_COMPARE_WITH_TIMEOUT(table->rowCount(),1,10000);
        QVERIFY(window.findChildren<zoey::Device *>().isEmpty());
        const auto id=table->item(0,0)->text().toLatin1();
        table->cellClicked(0,0);
        add->click();
        auto *node=window.findChild<zoey::Device *>();
        QVERIFY(node);
        QCOMPARE(node->id(),id);
        QTRY_VERIFY_WITH_TIMEOUT(node->available(),10000);
        QVERIFY(overview->text().contains("1/1"));
        QCOMPARE(table->item(0,3)->text(),QString("已配置"));
    }

    void discovery()
    {
        if (!qEnvironmentVariableIsSet("ZOEY_DISCOVERY_TEST")) QSKIP("requires virtual devices");
        zoey::AppController controller;
        zoey::MainWindow window(controller);
        window.show();
        auto *table = window.findChild<QTableWidget *>("discoveredNodes");
        auto *node = window.findChild<zoey::Device *>();
        auto *on = window.findChild<QPushButton *>("deviceOn");
        QVERIFY(table && node && on);
        QTRY_COMPARE_WITH_TIMEOUT(table->rowCount(), 2, 10000);
        QCOMPARE(table->item(0,0)->text(), QString("alpha"));
        QCOMPARE(table->item(0,1)->text(), QString("状态"));
        QCOMPARE(table->item(1,0)->text(), QString("beta"));
        QCOMPARE(table->item(1,3)->text(), QString("仅发现"));
        QCOMPARE(window.findChildren<zoey::Device *>().size(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(node->online(), 6000);
        QVERIFY(!node->available());
        QVERIFY(!on->isEnabled());
        QSignalSpy result(node, &zoey::Device::result);
        node->request(true);
        QCOMPARE(result.count(), 1);
        QVERIFY(!result.first().first().toBool());
        auto *input = window.findChild<QLineEdit *>("inputEdit");
        auto *send = window.findChild<QPushButton *>("sendButton");
        QVERIFY(input && send);
        QSignalSpy requests(&controller, &zoey::AppController::messageRequested);
        input->setText("打开设备 beta");
        send->click();
        QCOMPARE(requests.count(), 0);
        QCOMPARE(result.count(), 1);
    }

    void multiDeviceChat()
    {
        if (!qEnvironmentVariableIsSet("ZOEY_MULTI_TEST")) QSKIP("requires two virtual devices");
        zoey::AppController controller;
        zoey::MainWindow window(controller);
        window.show();
        auto *tabs = window.findChild<QTabWidget *>("deviceTabs");
        auto *input = window.findChild<QLineEdit *>("inputEdit");
        auto *send = window.findChild<QPushButton *>("sendButton");
        QVERIFY(tabs && input && send);
        QCOMPARE(tabs->count(), 4);
        auto *first = tabs->widget(0)->findChild<QPushButton *>("deviceOn");
        auto *second = tabs->widget(1)->findChild<QPushButton *>("deviceOn");
        auto *secondOff = tabs->widget(1)->findChild<QPushButton *>("deviceOff");
        QVERIFY(first && second && secondOff);
        QTRY_VERIFY_WITH_TIMEOUT(first->isEnabled() && second->isEnabled(),10000);
        QSignalSpy requests(&controller,&zoey::AppController::messageRequested);
        for (const auto &text : {"打开设备", "打开设备 unknown"}) {
            input->setText(text);
            send->click();
            QVERIFY(first->isEnabled() && second->isEnabled());
        }
        input->setText("打开设备 beta");
        send->click();
        QVERIFY(first->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(secondOff->isEnabled(),6000);
        QVERIFY(first->isEnabled());
        QCOMPARE(requests.count(),0);
        tabs->setCurrentIndex(1);
        secondOff->click();
        QTRY_VERIFY_WITH_TIMEOUT(second->isEnabled(),6000);
        QVERIFY(first->isEnabled());
    }

    void deviceChat()
    {
        if (!qEnvironmentVariableIsSet("ZOEY_UI_DEVICE_TEST")) QSKIP("requires virtual device");
        zoey::AppController controller;
        zoey::MainWindow window(controller);
        window.show();
        auto *nav=window.findChild<QPushButton *>("deviceButton");
        auto *on=window.findChild<QPushButton *>("deviceOn");
        auto *off=window.findChild<QPushButton *>("deviceOff");
        auto *input=window.findChild<QLineEdit *>("inputEdit");
        auto *send=window.findChild<QPushButton *>("sendButton");
        auto *chat=window.findChild<QPushButton *>("nav");
        QVERIFY(nav && on && off && input && send && chat);
        QSignalSpy requests(&controller,&zoey::AppController::messageRequested);
        nav->click();
        QTRY_VERIFY_WITH_TIMEOUT(on->isEnabled(),10000);
        chat->click();
        input->setText("打开设备");
        send->click();
        QTRY_VERIFY_WITH_TIMEOUT(off->isEnabled(),6000);
        auto *node = window.findChild<zoey::Device *>();
        QVERIFY(node && !node->property("chatPending").toBool());
        QCOMPARE(requests.count(),0);
        nav->click();
        off->click();
        QTRY_VERIFY_WITH_TIMEOUT(on->isEnabled(),6000);
        chat->click();
        input->setText("不要打开设备");
        send->click();
        QCOMPARE(requests.count(),1);
        QVERIFY(on->isEnabled());
    }

    void boundedArchive()
    {
        zoey::Archive db(nullptr);
        db.setEnabled(true);
        for (int i=0;i<51;++i) QVERIFY(db.append(QString::number(i),"ok"));
        QCOMPARE(db.count(),1);
        const auto messages=db.open(0);
        QCOMPARE(messages.size(),100);
        QCOMPARE(messages.first().content,QStringLiteral("1"));
        db.reset();
        QVERIFY(db.append("second","reply"));
        QCOMPARE(db.count(),2);
        QVERIFY(db.remove(0));
        QCOMPARE(db.count(),1);
        db.setEnabled(false);
        QVERIFY(db.append("ignored","ignored"));
        QCOMPARE(db.count(),1);
        QVERIFY(db.remove(0));
        QCOMPARE(db.count(),0);
    }

    void replyDoesNotEmbedResources()
    {
        zoey::ui::ReplyDocument doc;
        const auto html=doc.render("![test](file:///unavailable.png) <img src='file:///invalid.png'>");
        QVERIFY(!html.contains("<img",Qt::CaseInsensitive));
    }
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("ZoeyTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settingsDir.path());
    }
    void init() { QSettings().clear(); }

    void restoreSessionAndTheme()
    {
        const QString reply="**建议**\n\n- 读取负载\n- 执行 `free -m`";
        {
            zoey::AppController c;
            zoey::MainWindow w(c);
            auto *save=w.findChild<QCheckBox *>();
            QVERIFY(save && !save->isChecked());
            c.sendMessage("私人消息");
            c.handleReply("好的");
            w.findChild<QPushButton *>("historyButton")->click();
            QCOMPARE(w.findChild<QListWidget *>("sessions")->count(),0);
            save->click();
            c.newConversation();
            w.findChild<QPushButton *>("themeButton")->click();
            c.sendMessage("网关负载怎么看？");
            QVERIFY(!save->isEnabled());
            c.handleReply(reply);
            c.sendMessage("不要存");
            c.handleError("模拟超时");
        }
        zoey::AppController c;
        zoey::MainWindow w(c);
        w.show();
        c.setStatus("模型已就绪");
        QCOMPARE(w.findChild<QPushButton *>("themeButton")->text(),QString("浅色模式"));
        w.findChild<QPushButton *>("historyButton")->click();
        QCOMPARE(w.findChild<QListWidget *>("sessions")->count(),1);
        w.findChild<QPushButton *>("resumeButton")->click();
        auto *answer=w.findChild<QLabel *>("answer");
        QVERIFY(answer && answer->textFormat()==Qt::RichText);
        QVERIFY(!answer->text().contains("**建议**"));
        w.findChild<QPushButton *>("copyButton")->click();
        QCOMPARE(QApplication::clipboard()->text(),reply);
        QApplication::processEvents();
        const QString dir=qEnvironmentVariable("ZOEY_PREVIEW");
        if (!dir.isEmpty()) QVERIFY(w.grab().save(dir+"/dark.png"));
        auto *toggle=w.findChild<QPushButton *>("themeButton");
        const auto background = [&] {
            QApplication::processEvents();
            return w.grab().toImage().pixelColor(300,400).lightness();
        };
        QVERIFY(background()<80);
        toggle->click();
        QVERIFY(background()>220);
        toggle->click();
        QVERIFY(background()<80);
        QSignalSpy spy(&c,&zoey::AppController::messageRequested);
        c.sendMessage("解释第二条");
        const auto messages=spy.first().first().value<zoey::ChatMessages>();
        QCOMPARE(messages.size(),3);
        QCOMPARE(messages.at(1).content,reply);
    }
    void navigateAndReset()
    {
        zoey::AppController controller;
        controller.setStatus("模型已就绪");
        zoey::MainWindow window(controller);
        window.show();
        const auto capture = [&](const QString &name) {
            QApplication::processEvents();
            const QString dir = qEnvironmentVariable("ZOEY_PREVIEW");
            if (!dir.isEmpty()) QVERIFY(window.grab().save(dir+"/"+name+".png"));
        };
        capture("home");
        auto *pages = window.findChild<QStackedWidget *>();
        auto *monitor = window.findChild<QPushButton *>("gatewayButton");
        auto *analysis = window.findChild<QPushButton *>("analysisButton");
        auto *clear = window.findChild<QPushButton *>("newConversationButton");
        QVERIFY(pages && monitor && analysis && clear);
        monitor->click();
        QCOMPARE(pages->currentIndex(),1);
        capture("gateway");
        analysis->click();
        QCOMPARE(pages->currentIndex(),0);
        QVERIFY(!clear->isEnabled());
        controller.handleReply("这是一次本机采样。可以在模型推理时再次采样，对比内存使用率和系统负载。");
        QVERIFY(window.findChild<QPushButton *>("copyButton"));
        capture("chat");
        auto *user = window.findChild<QLabel *>("user");
        auto *answer = window.findChild<QLabel *>("answer");
        QVERIFY(user && answer);
        QVERIFY(user->width()>=350);
        QVERIFY(answer->width()>450);
        clear->click();
        QVERIFY(!window.findChild<QPushButton *>("copyButton"));
        window.resize(800,540);
        capture("compact");
        QVERIFY(window.width()<=800 && window.height()<=540);
    }

    void analysisUsesSnapshotAndPreservesDraft()
    {
        zoey::AppController controller;
        zoey::MainWindow window(controller);
        auto *button = window.findChild<QPushButton *>("analysisButton");
        auto *input = window.findChild<QLineEdit *>("inputEdit");
        auto *metrics = window.findChild<QLabel *>("metricsLabel");
        QVERIFY(button && input && metrics);
        QVERIFY(!button->isEnabled());
        controller.setStatus(QStringLiteral("模型已就绪"));
        QVERIFY(button->isEnabled());
        input->setText(QStringLiteral("未发送的草稿"));
        QSignalSpy requests(&controller, &zoey::AppController::messageRequested);
        button->click();
        QVERIFY(!button->isEnabled());
        button->click();
        QCOMPARE(requests.count(), 1);
        const auto messages = requests.first().first().value<zoey::ChatMessages>();
        QCOMPARE(messages.size(), 1);
        QVERIFY(messages.first().content.startsWith(metrics->text()));
        QVERIFY(metrics->text().contains(QStringLiteral("内存使用率")));
        QCOMPARE(input->text(), QStringLiteral("未发送的草稿"));
        controller.handleReply(QStringLiteral("分析完成"));
        QVERIFY(button->isEnabled());
        controller.setStatus(QStringLiteral("模型已停止"));
        QVERIFY(!button->isEnabled());
    }

    void sendButtonSubmitsMessageAndClearsInput()
    {
        zoey::AppController controller;
        zoey::MainWindow window(controller);
        auto *button = window.findChild<QPushButton *>("sendButton");
        auto *input = window.findChild<QLineEdit *>("inputEdit");
        QVERIFY(button);
        QVERIFY(input);
        QSignalSpy requests(&controller, &zoey::AppController::messageRequested);
        QVERIFY(requests.isValid());

        input->setText(QStringLiteral("你好"));
        button->click();

        QCOMPARE(requests.count(), 1);
        const auto messages = requests.at(0).at(0).value<zoey::ChatMessages>();
        QCOMPARE(messages.size(), 1);
        QCOMPARE(messages.first().role, zoey::ChatMessage::Role::User);
        QCOMPARE(messages.first().content, QStringLiteral("你好"));
        QVERIFY(input->text().isEmpty());
    }

    void externalStateChangeUpdatesWindow()
    {
        zoey::AppController controller;
        zoey::MainWindow window(controller);
        auto *label = window.findChild<QLabel *>("statusLabel");
        QVERIFY(label);
        const QString initialStatus = label->text();

        controller.startListening();

        QVERIFY(label->text() != initialStatus);
        QCOMPARE(label->text(), controller.status());
    }

    void newWindowDisplaysExistingState()
    {
        zoey::AppController controller;
        controller.startListening();
        zoey::MainWindow window(controller);
        auto *label = window.findChild<QLabel *>("statusLabel");
        QVERIFY(label);
        QCOMPARE(label->text(), controller.status());
    }

    void windowCanCloseAndBeDestroyed()
    {
        zoey::AppController controller;
        // Reproduce the old destructor bug without relying on zero-filled memory.
        alignas(zoey::MainWindow) unsigned char storage[sizeof(zoey::MainWindow)];
        std::memset(storage, 0xa5, sizeof(storage));
        auto *window = new (storage) zoey::MainWindow(controller);
        window->show();
        QVERIFY(window->close());
        window->~MainWindow();

        // The controller is owned by main(), not by the window.
        controller.startListening();
    }
};

QTEST_MAIN(MainWindowTest)
#include "tst_mainwindow.moc"
