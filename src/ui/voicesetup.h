#pragma once
#include "core/voiceservice.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSet>
#include <QStandardPaths>
#include <QPushButton>
#include <QVBoxLayout>

namespace zoey::ui {

// Enumerate ALSA PCM names only when requested; listing is not recording.
class VoiceDeviceDialog : public QDialog {
public:
    explicit VoiceDeviceDialog(const QString &recorder,QWidget *parent=nullptr) : QDialog(parent)
    {
        setWindowTitle("选择 ALSA 输入设备");
        resize(470,350);
        auto *layout=new QVBoxLayout(this);
        status=new QLabel("正在枚举本地 PCM 设备…");
        status->setObjectName("voiceDeviceListStatus");
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        layout->addWidget(status);
        list=new QListWidget;
        list->setObjectName("voiceDeviceList");
        layout->addWidget(list);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
        auto *use=buttons->addButton("使用所选设备",QDialogButtonBox::AcceptRole);
        use->setObjectName("voiceDeviceUse");
        use->setEnabled(false);
        layout->addWidget(buttons);
        // Qt may assign a current item when the view gains focus. That is not user selection.
        connect(list,&QListWidget::currentItemChanged,this,[=](QListWidgetItem *,QListWidgetItem *) {
            use->setEnabled(false);
        });
        const auto choose=[=](QListWidgetItem *item) {
            use->setEnabled(item && item==list->currentItem() && process.state()==QProcess::NotRunning && !failed);
        };
        connect(list,&QListWidget::itemClicked,this,choose);
        connect(list,&QListWidget::itemActivated,this,choose);
        connect(buttons,&QDialogButtonBox::accepted,this,[=]{
            if (use->isEnabled() && list->currentItem()) accept();
        });
        connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        timeout.setSingleShot(true);
        connect(&timeout,&QTimer::timeout,this,[this]{ fail("设备枚举超时，可手动填写设备名。"); });
        connect(&process,&QProcess::started,this,[this]{ if (failed) process.kill(); });
        connect(&process,&QProcess::readyReadStandardOutput,this,[this]{ drain(); });
        connect(&process,&QProcess::readyReadStandardError,this,[this]{ process.readAllStandardError(); });
        connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
            if (error==QProcess::FailedToStart) fail("无法启动录音程序，请检查路径。");
        });
        connect(&process,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this](int code,QProcess::ExitStatus exitStatus){
            timeout.stop();
            drain();
            if (failed) return;
            if (code!=0 || exitStatus!=QProcess::NormalExit) {
                fail("设备枚举失败，可手动填写设备名。");
                return;
            }
            QSet<QString> seen;
            for (const auto &line:QString::fromUtf8(output).split('\n')) {
                if (line.isEmpty() || line.front().isSpace()) continue; // ALSA indents descriptions
                const auto name=line.trimmed();
                if (name.isEmpty() || name.size()>256 || seen.contains(name)) continue;
                seen.insert(name);
                list->addItem(name);
                if (list->count()==128) break;
            }
            output.clear();
            list->setCurrentRow(-1); // do not silently choose a device
            status->setText(list->count() ? "点击或回车选择设备，再点击使用。枚举不代表可录音，请用麦克风测试确认。" :
                "未找到可列举的 PCM 名称，可手动填写。");
        });
        const auto exe=QStandardPaths::findExecutable(recorder);
        if (exe.isEmpty()) { fail("无法找到录音程序，请检查路径。"); return; }
        timeout.start(5000);
        process.start(exe,{"-L"});
    }
    ~VoiceDeviceDialog() override {
        timeout.stop();
        process.disconnect(this);
        if (process.state()!=QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(1000);
        }
    }
    QString selectedDevice() const { return list->currentItem() ? list->currentItem()->text() : QString(); }

private:
    void fail(const QString &message) {
        if (failed) return;
        failed=true;
        timeout.stop();
        output.clear();
        status->setText(message);
        if (process.state()!=QProcess::NotRunning) process.kill();
    }
    void drain() {
        const auto chunk=process.readAllStandardOutput();
        if (failed) return;
        if (chunk.size()>65536-output.size()) { fail("设备枚举输出过长，可手动填写。"); return; }
        output.append(chunk);
    }
    QProcess process;
    QTimer timeout;
    QByteArray output;
    bool failed=false;
    QLabel *status=nullptr;
    QListWidget *list=nullptr;
};

class VoiceSetupDialog : public QDialog {
public:
    explicit VoiceSetupDialog(const VoiceConfig &c,QWidget *parent=nullptr) : QDialog(parent)
    {
        setWindowTitle("本地语音设置");
        resize(650,540);
        auto *layout=new QVBoxLayout(this);
        auto *hint=new QLabel("选择已安装的本地程序和模型。不下载；仅在明确点击试录时打开麦克风。启动时环境变量仍优先于保存的设置。");
        hint->setWordWrap(true);
        layout->addWidget(hint);
        auto *form=new QFormLayout;
        const auto field=[=](const QString &label,const char *name,const QString &text,bool browse) {
            auto *edit=new QLineEdit(text);
            edit->setObjectName(name);
            edit->setMaxLength(4096);
            if (browse) {
                auto *row=new QHBoxLayout;
                row->addWidget(edit,1);
                auto *pick=new QPushButton("浏览");
                pickers.append(pick);
                row->addWidget(pick);
                form->addRow(label,row);
                connect(pick,&QPushButton::clicked,this,[=]{
                    const auto path=QFileDialog::getOpenFileName(this,"选择本地文件",edit->text());
                    if (!path.isEmpty()) edit->setText(path);
                });
            } else form->addRow(label,edit);
            return edit;
        };
        recorder=field("录音程序","voiceRecorder",c.recorder,true);
        device=field("ALSA 输入设备","voiceDevice",c.recordDevice,false);
        auto *chooseDevice=new QPushButton("列出本地 ALSA 设备");
        chooseDevice->setObjectName("voiceChooseDevice");
        pickers.append(chooseDevice);
        form->addRow(QString(),chooseDevice);
        connect(chooseDevice,&QPushButton::clicked,this,[=]{
            VoiceDeviceDialog picker(recorder->text().trimmed(),this);
            if (picker.exec()==QDialog::Accepted && !picker.selectedDevice().isEmpty())
                device->setText(picker.selectedDevice());
        });
        device->setToolTip("默认 default；使用 arecord -L 查看这台 Linux 主机的可用设备名。");
        recognizer=field("Whisper 程序","voiceRecognizer",c.recognizer,true);
        model=field("本地 Whisper 模型","voiceModel",c.model,true);
        language=field("识别语言","voiceLanguage",c.language,false);
        synth=field("朗读程序","voiceSynth",c.synthesizer,true);
        voice=field("朗读语言/音色","voiceName",c.voice,false);
        layout->addLayout(form);
        status=new QLabel;
        status->setObjectName("voiceSetupStatus");
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        layout->addWidget(status);
        auto *testHint=new QLabel("本地自检：可先单独测试麦克风，再试录核对识别文字；独立试听固定语句。不需要大模型，不发送聊天或保存配置。");
        testHint->setWordWrap(true);
        layout->addWidget(testHint);
        auto *testRow=new QHBoxLayout;
        auto *testMic=new QPushButton("测试麦克风");
        testMic->setObjectName("voiceTestMic");
        auto *testRecord=new QPushButton("开始试录");
        testRecord->setObjectName("voiceTestRecord");
        auto *testSpeak=new QPushButton("试听朗读");
        testSpeak->setObjectName("voiceTestSpeak");
        auto *testCancel=new QPushButton("停止自检");
        testCancel->setObjectName("voiceTestCancel");
        for (auto *button:{testMic,testRecord,testSpeak,testCancel}) testRow->addWidget(button);
        layout->addLayout(testRow);
        auto *testStatus=new QLabel("尚未开始自检。");
        testStatus->setObjectName("voiceTestStatus");
        testStatus->setTextFormat(Qt::PlainText);
        testStatus->setWordWrap(true);
        layout->addWidget(testStatus);
        auto *testTranscript=new QLabel;
        testTranscript->setObjectName("voiceTestTranscript");
        testTranscript->setTextFormat(Qt::PlainText);
        testTranscript->setWordWrap(true);
        testTranscript->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(testTranscript);
        auto *testDiagnostics=new QLabel;
        testDiagnostics->setObjectName("voiceTestDiagnostics");
        testDiagnostics->setTextFormat(Qt::PlainText);
        testDiagnostics->setTextInteractionFlags(Qt::TextSelectableByMouse);
        testDiagnostics->setWordWrap(true);
        layout->addWidget(testDiagnostics);
        auto *testService=new VoiceService(c,this);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Save)->setText("保存并应用");
        layout->addWidget(buttons);
        const auto sync=[=] {
            const auto c=value();
            status->setText(c.readiness());
            const bool idle=testService->mode()==VoiceService::Mode::Idle;
            for (auto *edit:{recorder,device,recognizer,model,language,synth,voice})
                edit->setEnabled(idle);
            for (auto *picker:pickers) picker->setEnabled(idle);
            const bool mic=testService->microphoneTestActive();
            const bool fullRecording=testService->mode()==VoiceService::Mode::Recording && !mic;
            testMic->setText(mic ? "停止测试" : "测试麦克风");
            testMic->setEnabled(idle || mic);
            testRecord->setText(fullRecording ? "停止试录" : "开始试录");
            testRecord->setEnabled(idle || fullRecording);
            testSpeak->setEnabled(idle);
            testCancel->setEnabled(!idle);
            buttons->button(QDialogButtonBox::Save)->setEnabled(idle && !c.recorder.isEmpty() &&
                !c.recognizer.isEmpty() && !c.recordDevice.isEmpty() && !c.language.isEmpty() &&
                !c.synthesizer.isEmpty() && !c.voice.isEmpty());
        };
        for (auto *edit:{recorder,device,recognizer,model,language,synth,voice})
            connect(edit,&QLineEdit::textChanged,this,[=]{
                testTranscript->clear();
                testDiagnostics->clear();
                testStatus->setText("配置已修改，尚未重新自检。");
                sync();
            });
        connect(testService,&VoiceService::changed,this,[=]{
            testStatus->setText(testService->status());
            testDiagnostics->setText(testService->diagnostics());
            sync();
        });
        connect(testService,&VoiceService::transcriptReady,this,[=](const QString &text){
            testTranscript->setText("识别文字："+text);
        });
        connect(testMic,&QPushButton::clicked,this,[=]{
            if (testService->microphoneTestActive()) { testService->stopRecording(); return; }
            if (!testService->configure(value())) return;
            testTranscript->clear();
            testService->testMicrophone();
        });
        connect(testRecord,&QPushButton::clicked,this,[=]{
            if (testService->mode()==VoiceService::Mode::Recording) {
                testService->stopRecording();
                return;
            }
            if (!testService->configure(value())) return;
            testTranscript->clear();
            testService->record();
        });
        connect(testSpeak,&QPushButton::clicked,this,[=]{
            if (!testService->configure(value())) return;
            testService->speak("你好，我是 Zoey。这是本地语音测试。");
        });
        connect(testCancel,&QPushButton::clicked,testService,&VoiceService::cancel);
        connect(this,&QDialog::finished,testService,[=]{ testService->cancel(); });
        connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        sync();
    }

    VoiceConfig value() const {
        VoiceConfig c;
        c.recorder=recorder->text().trimmed();
        c.recordDevice=device->text().trimmed();
        c.recognizer=recognizer->text().trimmed();
        c.model=model->text().trimmed();
        c.language=language->text().trimmed();
        c.synthesizer=synth->text().trimmed();
        c.voice=voice->text().trimmed();
        return c;
    }

private:
    QLineEdit *recorder=nullptr,*device=nullptr,*recognizer=nullptr,*model=nullptr,
        *language=nullptr,*synth=nullptr,*voice=nullptr;
    QLabel *status=nullptr;
    QList<QPushButton *> pickers;
};
}
