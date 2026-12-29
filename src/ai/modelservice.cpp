#include "modelservice.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

namespace zoey {
ModelService::ModelService(const ModelConfig &config, QObject *parent)
    : QObject(parent), m_config(config), m_process(new QProcess(this)),
      m_networkManager(new QNetworkAccessManager(this))
{
    config.runtime->managed = true;
    m_process->setProcessChannelMode(QProcess::ForwardedChannels);
    connect(m_process,&QProcess::started,this,[this]{ if (!stopping) poll(); });
    connect(m_process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) fail(m_process->errorString());
    });
    connect(m_process,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this] {
        if (stopping) {
            stopping = false;
            if (restart) launch();
            else fail("模型已卸载");
        } else if (router && switching) fallback();
        else fail("模型服务退出，请检查日志或重新加载");
    });
}

ModelService::~ModelService()
{
    m_process->disconnect(this);
    if (m_process->state() != QProcess::NotRunning) {
        m_process->terminate();
        if (!m_process->waitForFinished(3000)) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
    }
}

qint64 ModelService::pid() const { return m_process->processId(); }

void ModelService::start()
{
    const auto saved = QSettings().value("models/last").toString();
    select(m_config.files().contains(saved) ? saved : QString());
}

void ModelService::select(const QString &file)
{
    if (switching || m_config.runtime->requests) return;
    if (!file.isEmpty() && !m_config.files().contains(file)) return;
    const auto profile = ModelConfig::profile(file);
    const bool reuse = router && !file.isEmpty() && m_config.runtime->ready &&
        profile.threads == running.threads && profile.context == running.context;
    target = file;
    running = profile;
    switching = true;
    m_config.runtime->ready = false;
    ++epoch;
    requested = false;
    polls = 0;
    emit statusChanged("模型加载中…");
    if (reuse) { poll(); return; }
    router = !file.isEmpty() && !qEnvironmentVariableIsSet("ZOEY_NO_ROUTER");
    stop(true);
}

void ModelService::unload()
{
    if (m_config.runtime->requests || stopping) return;
    ++epoch;
    switching = true;
    m_config.runtime->ready = false;
    stop(false);
}

void ModelService::stop(bool again)
{
    restart = again;
    if (m_process->state() == QProcess::NotRunning) {
        if (again) launch();
        else fail("模型已卸载");
        return;
    }
    stopping = true;
    const int version = epoch;
    m_process->terminate();
    QTimer::singleShot(5000,this,[this,version] {
        if (version == epoch && stopping) m_process->kill();
    });
}

void ModelService::launch()
{
    const QDir dir(m_config.llamaDirectory);
    QStringList args{"--host",m_config.host,"--port",QString::number(m_config.port),
        "-c",QString::number(running.context),"-t",QString::number(running.threads),"--jinja"};
    if (target.isEmpty()) args << "-hf" << m_config.modelId;
    else if (router) args << "--models-dir" << m_config.folder << "--models-max" << "1";
    else args << "-m" << QDir(m_config.folder).filePath(target);
    m_process->setWorkingDirectory(dir.absolutePath());
    m_process->start(dir.filePath("build/bin/llama-server"),args);
}

void ModelService::fallback()
{
    ++epoch;
    router = false;
    polls = 0;
    emit statusChanged("切换到单模型模式…");
    stop(true);
}

void ModelService::fail(const QString &reason)
{
    ++epoch;
    switching = false;
    m_config.runtime->ready = false;
    emit statusChanged(reason);
}

void ModelService::success(const QString &id)
{
    switching = false;
    auto &rt = *m_config.runtime;
    rt.id = id;
    rt.profile = running;
    rt.ready = true;
    QSettings().setValue("models/last",target);
    emit activated();
    emit statusChanged("模型已就绪");
}

void ModelService::poll()
{
    if (!switching || stopping || m_process->state()!=QProcess::Running) return;
    if (++polls > 300) { fail("加载超时，请卸载后重试"); return; }
    const int version = epoch;
    QNetworkRequest req(m_config.endpoint(router ? "/models" : "/health"));
    req.setTransferTimeout(m_config.healthTimeoutMs);
    auto *reply = m_networkManager->get(req);
    connect(reply,&QNetworkReply::finished,this,[this,reply,version] {
        reply->deleteLater();
        if (version != epoch || stopping || !switching) return;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (router && (code == 404 || code == 405)) { fallback(); return; }
        if (!reply->error() && code == 200) {
            if (!router) { success(target.isEmpty() ? m_config.modelId : target); return; }
            const auto models = QJsonDocument::fromJson(reply->readAll()).object()["data"].toArray();
            QString id, state;
            for (const auto &item : models) {
                const auto model = item.toObject();
                const auto key = model["id"].toString();
                if (key != target && key != QFileInfo(target).completeBaseName()) continue;
                id = key;
                const auto status = model["status"].toObject();
                state = status["value"].toString();
                if (status["failed"].toBool()) { fallback(); return; }
                break;
            }
            if (id.isEmpty()) { fallback(); return; }
            if (state == "loaded") { success(id); return; }
            if (!requested && state != "loading") {
                requested = true;
                QNetworkRequest load(m_config.endpoint("/models/load"));
                load.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
                load.setTransferTimeout(120000);
                auto *r = m_networkManager->post(load,QJsonDocument(QJsonObject{{"model",id}}).toJson());
                connect(r,&QNetworkReply::finished,this,[this,r,version] {
                    r->deleteLater();
                    if (version!=epoch || !switching) return;
                    if (r->error() || !QJsonDocument::fromJson(r->readAll()).object()["success"].toBool())
                        fallback();
                    else poll();
                });
                return;
            }
        }
        QTimer::singleShot(m_config.healthRetryIntervalMs,this,[this,version] {
            if (version == epoch) poll();
        });
    });
}
}
