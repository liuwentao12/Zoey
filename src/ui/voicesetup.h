#pragma once
#include "core/voiceservice.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace zoey::ui {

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
