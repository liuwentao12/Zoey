#pragma once

#include "modelconfig.h"

#include <QObject>
#include <QString>

class QProcess;
class QNetworkAccessManager;

namespace zoey {

// 管理本应用启动的 llama-server；健康检查成功才表示模型就绪。
// 对话协议独立放在 AiClient 中，服务状态通过 Core 传给窗口。
class ModelService : public QObject
{
    Q_OBJECT

public:
    explicit ModelService(const ModelConfig &config, QObject *parent = nullptr);
    ~ModelService() override;

    void start(); // 已启动或正在启动时，重复调用不再创建新进程。

    void select(const QString &file);
    void unload();
    const ModelConfig &config() const { return m_config; }
    QString selected() const { return target; }
    qint64 pid() const;
    bool isSwitching() const { return switching; }
signals:
    void activated();
    void statusChanged(const QString &status);

private:
    void launch();
    void stop(bool restart);
    void poll();
    void success(const QString &id);
    void fail(const QString &reason);
    void fallback();
    QString target;
    bool switching=false, stopping=false, restart=false, router=false, requested=false;
    int epoch=0, polls=0;
    ModelProfile running;

    const ModelConfig m_config;
    // 两者均为 Qt 子对象；析构函数只额外负责停止外部进程。
    QProcess *m_process;
    QNetworkAccessManager *m_networkManager;
};

} // namespace zoey
