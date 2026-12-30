#pragma once

#include <QObject>
#include <QProcess>
#include <QPointer>
#include <QTimer>
#include <QTemporaryDir>
#include <memory>

namespace zoey {

struct VoiceConfig {
    QString recorder = "arecord";
    QString recordDevice = "default";
    QString recognizer = "whisper-cli";
    QString model;
    QString language = "zh";
    QString synthesizer = "espeak-ng";
    QString voice = "cmn";
    static VoiceConfig environment();
    bool save() const;
    QString readiness() const;
};

// Explicitly started local speech only. No network, background microphone or auto-send.
class VoiceService : public QObject {
    Q_OBJECT
public:
    enum class Mode { Idle, Recording, Recognizing, Speaking };
    Q_ENUM(Mode)
    explicit VoiceService(const VoiceConfig &config, QObject *parent=nullptr);
    ~VoiceService() override;

    Mode mode() const { return m_mode; }
    QString status() const { return m_status; }
    const VoiceConfig &config() const { return m_config; }
    bool configure(const VoiceConfig &config);
    void record();
    // An explicitly targeted capture never delivers its transcript to another page.
    void recordFor(QObject *owner);
    QObject *owner() const { return m_owner.data(); }
    void stopRecording();
    void speak(const QString &text);
    void cancel();

signals:
    void changed();
    void transcriptReady(const QString &text);
    void transcriptReadyFor(QObject *owner,const QString &text);

private:
    void launch(Mode mode,const QString &program,const QStringList &args,int timeout);
    void drain();
    void processFinished(int code,QProcess::ExitStatus status);
    void recognize();
    void finish(QString status);
    void interrupt(const QString &status);
    bool writeWav(const QString &file);

    VoiceConfig m_config;
    QProcess m_process;
    QTimer m_timeout;
    Mode m_mode=Mode::Idle;
    QString m_status="本地语音 · 录音后核对文字再发送";
    QString m_interruption;
    QByteArray m_pcm, m_speech;
    bool m_stopping=false;
    bool m_targeted=false;
    QPointer<QObject> m_owner;
    QMetaObject::Connection m_ownerDestroyed;
    std::unique_ptr<QTemporaryDir> m_temp;
};

}
