#include "voiceservice.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSettings>
#include <QtEndian>

namespace zoey {
namespace {
constexpr int SampleRate=16000;
constexpr int MaxSeconds=15;
constexpr int MaxPcmBytes=SampleRate*2*MaxSeconds;
constexpr int MinPcmBytes=SampleRate/2; // 250 ms of mono 16-bit samples
constexpr int MaxTextBytes=4096;

QString program(const QString &name)
{
    return name.isEmpty() ? QString() : QStandardPaths::findExecutable(name);
}
}

VoiceConfig VoiceConfig::environment()
{
    VoiceConfig c;
    QSettings settings;
    settings.beginGroup("voice");
    const auto resolve=[&](const char *env,const char *key,const QString &fallback) {
        return qEnvironmentVariable(env,settings.value(key,fallback).toString());
    };
    c.recorder=resolve("ZOEY_RECORD_COMMAND","recorder",c.recorder);
    c.recordDevice=resolve("ZOEY_RECORD_DEVICE","recordDevice",c.recordDevice);
    c.recognizer=resolve("ZOEY_WHISPER_CLI","recognizer",c.recognizer);
    c.model=resolve("ZOEY_WHISPER_MODEL","model",c.model);
    c.language=resolve("ZOEY_VOICE_LANGUAGE","language",c.language);
    c.synthesizer=resolve("ZOEY_SPEAK_COMMAND","synthesizer",c.synthesizer);
    c.voice=resolve("ZOEY_SPEAK_VOICE","voice",c.voice);
    return c;
}

bool VoiceConfig::save() const
{
    QSettings settings;
    settings.beginGroup("voice");
    settings.setValue("recorder",recorder);
    settings.setValue("recordDevice",recordDevice);
    settings.setValue("recognizer",recognizer);
    settings.setValue("model",model);
    settings.setValue("language",language);
    settings.setValue("synthesizer",synthesizer);
    settings.setValue("voice",voice);
    settings.endGroup();
    settings.sync();
    return settings.status()==QSettings::NoError;
}

QString VoiceConfig::readiness() const
{
    QStringList missing;
    if (program(recorder).isEmpty()) missing << "录音程序";
    if (program(recognizer).isEmpty()) missing << "Whisper 程序";
    const QFileInfo file(model);
    if (!file.isFile() || !file.isReadable()) missing << "Whisper 模型";
    if (program(synthesizer).isEmpty()) missing << "朗读程序";
    return missing.isEmpty() ? QString("本地程序和模型文件已找到；实际音频设备需录音/朗读验收。") :
        QString("未找到或不可读：")+missing.join("、")+"。可先保存，安装后再验收。";
}

bool VoiceService::configure(const VoiceConfig &config)
{
    if (m_mode!=Mode::Idle || m_process.state()!=QProcess::NotRunning) return false;
    m_config=config;
    m_diagnostics.clear();
    m_status="语音配置已应用 · 请录音或朗读验收。";
    emit changed();
    return true;
}

VoiceService::VoiceService(const VoiceConfig &config,QObject *parent)
    : QObject(parent),m_config(config)
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout,&QTimer::timeout,this,[this] { interrupt("本地语音操作超时，已停止。"); });
    connect(&m_process,&QProcess::readyReadStandardOutput,this,&VoiceService::drain);
    connect(&m_process,&QProcess::readyReadStandardError,this,[this] { m_process.readAllStandardError(); });
    connect(&m_process,&QProcess::started,this,[this] {
        if (!m_interruption.isEmpty()) { m_process.kill(); return; }
        if (m_mode==Mode::Recording && m_stopping) m_process.terminate();
        if (m_mode==Mode::Speaking) {
            m_process.write(m_speech);
            m_process.closeWriteChannel();
            m_speech.clear();
        }
    });
    connect(&m_process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error) {
        if (error==QProcess::FailedToStart) {
            noteStage(m_interruption.isEmpty() ? "无法启动进程" : m_interruption);
            finish(m_interruption.isEmpty() ? "无法启动本地语音程序，请检查安装和权限。" : m_interruption);
        }
    });
    connect(&m_process,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
        this,&VoiceService::processFinished);
}

VoiceService::~VoiceService()
{
    // Never start recognition or emit a result during window teardown.
    m_timeout.stop();
    m_process.disconnect(this);
    if (m_process.state()!=QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

void VoiceService::launch(Mode mode,const QString &exe,const QStringList &args,int timeout)
{
    m_mode=mode;
    m_stageClock.start();
    m_timeout.start(timeout);
    m_process.start(exe,args);
    emit changed();
}

void VoiceService::record()
{
    recordFor(nullptr);
}

void VoiceService::recordFor(QObject *owner)
{
    startRecording(owner,false);
}

void VoiceService::testMicrophone()
{
    startRecording(nullptr,true);
}

void VoiceService::startRecording(QObject *owner,bool microphoneOnly)
{
    if (m_mode!=Mode::Idle) return;
    m_microphoneOnly=microphoneOnly;
    m_diagnostics.clear();
    m_targeted=owner!=nullptr;
    m_owner=owner;
    if (owner) m_ownerDestroyed=connect(owner,&QObject::destroyed,this,[this]{ cancel(); });
    const QFileInfo model(m_config.model);
    if (!microphoneOnly && (!model.isFile() || !model.isReadable())) {
        finish("未配置本地 Whisper 模型，请打开语音设置或设置 ZOEY_WHISPER_MODEL。");
        return;
    }
    const auto exe=program(m_config.recorder);
    if (exe.isEmpty() || (!microphoneOnly && program(m_config.recognizer).isEmpty())) {
        finish(microphoneOnly ? "缺少录音程序，请检查 arecord。" : "缺少 arecord 或 whisper-cli，请检查本地语音依赖。");
        return;
    }
    if (!microphoneOnly) {
        m_temp=std::make_unique<QTemporaryDir>();
        if (!m_temp->isValid()) { finish("无法创建临时录音目录。"); return; }
    }
    m_pcm.clear();
    m_stopping=false;
    m_status=microphoneOnly ? "麦克风测试中 · 最长 15 秒，再点一次停止。" : "录音中 · 最长 15 秒，再点一次停止。";
    launch(Mode::Recording,exe,{"-D",m_config.recordDevice.isEmpty()?QString("default"):m_config.recordDevice,"-q","-t","raw","-f","S16_LE","-r","16000","-c","1","-d","15"},17000);
}

void VoiceService::stopRecording()
{
    if (m_mode!=Mode::Recording || m_stopping) return;
    m_stopping=true;
    m_status="正在停止录音…";
    m_timeout.start(2500);
    if (m_process.state()==QProcess::Running) m_process.terminate();
    emit changed();
}

void VoiceService::drain()
{
    const auto chunk=m_process.readAllStandardOutput();
    if (m_mode!=Mode::Recording || !m_interruption.isEmpty()) return;
    if (chunk.size()>MaxPcmBytes-m_pcm.size()) {
        interrupt("录音超过 15 秒限制，已取消。");
        return;
    }
    m_pcm.append(chunk);
}

bool VoiceService::writeWav(const QString &file)
{
    const auto size=m_pcm.size() & ~1;
    if (size<MinPcmBytes) return false;
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly)) return false;
    QDataStream data(&out);
    data.setByteOrder(QDataStream::LittleEndian);
    data.writeRawData("RIFF",4);
    data << quint32(size+36);
    data.writeRawData("WAVEfmt ",8);
    data << quint32(16) << quint16(1) << quint16(1) << quint32(SampleRate)
         << quint32(SampleRate*2) << quint16(2) << quint16(16);
    data.writeRawData("data",4);
    data << quint32(size);
    return data.writeRawData(m_pcm.constData(),size)==size &&
        data.status()==QDataStream::Ok && out.flush();
}

void VoiceService::recognize()
{
    const auto wav=m_temp->filePath("capture.wav");
    if (!writeWav(wav)) { finish("录音过短或写入失败，请重试。"); return; }
    m_pcm.clear();
    const auto exe=program(m_config.recognizer);
    if (exe.isEmpty()) { finish("找不到 whisper-cli。"); return; }
    m_status="正在本地识别语音…";
    launch(Mode::Recognizing,exe,{"-m",QFileInfo(m_config.model).absoluteFilePath(),
        "-f",wav,"-l",m_config.language,"-otxt","-of",m_temp->filePath("result"),"-nt"},120000);
}

void VoiceService::speak(const QString &text)
{
    if (m_mode!=Mode::Idle) return;
    m_diagnostics.clear();
    const auto payload=text.trimmed().toUtf8();
    if (payload.isEmpty() || payload.size()>MaxTextBytes) {
        finish("回复为空或太长，无法朗读。");
        return;
    }
    const auto exe=program(m_config.synthesizer);
    if (exe.isEmpty()) { finish("缺少 espeak-ng，无法本地朗读。"); return; }
    m_speech=payload+"\n";
    m_status="正在本地朗读…";
    launch(Mode::Speaking,exe,{"--stdin","-v",m_config.voice},120000);
}

void VoiceService::cancel()
{
    if (m_mode!=Mode::Idle) interrupt("已取消语音操作。");
}

void VoiceService::interrupt(const QString &status)
{
    m_interruption=status;
    m_timeout.stop();
    if (m_process.state()!=QProcess::NotRunning) m_process.kill();
    else finish(status);
}

QString VoiceService::stageName() const
{
    switch (m_mode) {
    case Mode::Recording: return "录音";
    case Mode::Recognizing: return "识别";
    case Mode::Speaking: return "朗读";
    default: return {};
    }
}

void VoiceService::noteStage(const QString &outcome)
{
    const auto stage=stageName();
    if (stage.isEmpty() || !m_stageClock.isValid()) return;
    // Process wall duration includes startup and shutdown; PCM duration is independent.
    m_diagnostics << stage+"耗时："+QString::number(m_stageClock.elapsed())+" ms";
    if (m_mode==Mode::Recording)
        m_diagnostics << "采样音频："+QString::number(qint64(m_pcm.size() & ~1)*1000/(SampleRate*2))+" ms";
    m_diagnostics << stage+outcome;
    m_stageClock.invalidate();
}

void VoiceService::processFinished(int code,QProcess::ExitStatus exitStatus)
{
    m_timeout.stop();
    drain();
    if (m_mode==Mode::Idle) return;
    if (!m_interruption.isEmpty()) {
        noteStage("中断："+m_interruption);
        finish(m_interruption); return;
    }
    const bool ok=exitStatus==QProcess::NormalExit && code==0;
    noteStage(m_mode==Mode::Recording && m_stopping ? "用户停止" :
        (exitStatus==QProcess::NormalExit ? "退出码："+QString::number(code) : QString("进程异常退出")));
    if (m_mode==Mode::Recording) {
        if (!ok && !m_stopping) { finish("录音失败，请检查麦克风及 ALSA 默认设备。"); return; }
        if (m_microphoneOnly) {
            const auto size=m_pcm.size() & ~1;
            if (size<MinPcmBytes) { finish("采样过短，请重新测试麦克风。"); return; }
            int peak=0;
            for (int i=0;i<size;i+=2) {
                const auto sample=qFromLittleEndian<qint16>(m_pcm.constData()+i);
                peak=qMax(peak,qAbs(int(sample)));
            }
            m_diagnostics << "峰值："+(peak>0 && peak*100<32768 ? QString("<1%") : QString::number(peak*100/32768)+"%");
            if (peak==0) finish("麦克风测试完成 · 数字采样全零，请检查输入设备或静音。");
            else finish("麦克风测试完成 · 已收到非零数字采样，不代表语音清晰。");
            return;
        }
        recognize();
    } else if (m_mode==Mode::Recognizing) {
        if (!ok) { finish("本地语音识别失败，请检查模型和 whisper-cli。"); return; }
        QFile file(m_temp->filePath("result.txt"));
        if (!file.open(QIODevice::ReadOnly) || file.size()>MaxTextBytes) {
            finish("识别结果缺失或过长，请重试。"); return;
        }
        const auto text=QString::fromUtf8(file.readAll()).simplified();
        file.close();
        if (text.isEmpty()) { finish("未识别到有效文字，请重试。"); return; }
        const auto recipient=m_owner;
        const bool targeted=m_targeted;
        finish("识别完成 · 请核对文字后发送。");
        if (targeted) {
            if (recipient) emit transcriptReadyFor(recipient.data(),text);
        } else emit transcriptReady(text);
    } else if (m_mode==Mode::Speaking) {
        finish(ok ? "朗读完成。" : "朗读失败，请检查扬声器和本地语音。");
    }
}

void VoiceService::finish(QString status)
{
    m_timeout.stop();
    m_stageClock.invalidate();
    disconnect(m_ownerDestroyed);
    m_owner.clear();
    m_targeted=false;
    m_mode=Mode::Idle;
    m_pcm.clear();
    m_speech.clear();
    m_temp.reset();
    m_stopping=false;
    m_microphoneOnly=false;
    m_interruption.clear();
    m_status=status;
    emit changed();
}
}
