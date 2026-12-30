#pragma once
#include "core/voiceservice.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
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
        resize(620,390);
        auto *layout=new QVBoxLayout(this);
        auto *hint=new QLabel("选择已安装的本地程序和模型。仅保存路径，不下载、不打开麦克风。启动时环境变量仍优先于保存的设置。");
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
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Save)->setText("保存并应用");
        layout->addWidget(buttons);
        const auto sync=[=] {
            const auto c=value();
            status->setText(c.readiness());
            buttons->button(QDialogButtonBox::Save)->setEnabled(!c.recorder.isEmpty() &&
                !c.recognizer.isEmpty() && !c.recordDevice.isEmpty() && !c.language.isEmpty() &&
                !c.synthesizer.isEmpty() && !c.voice.isEmpty());
        };
        for (auto *edit:{recorder,device,recognizer,model,language,synth,voice})
            connect(edit,&QLineEdit::textChanged,this,sync);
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
};
}
