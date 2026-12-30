#pragma once

#include "modelconfig.h"
#include "common/chatmessage.h"

#include <QObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

namespace zoey {

// 只处理对话 HTTP 协议；服务进程由 ModelService 管理，业务状态由 Core 管理。
class AiClient : public QObject
{
    Q_OBJECT

public:
    explicit AiClient(const ModelConfig &config, QObject *parent = nullptr);
    ~AiClient() override;

    // 异步发送 Core 提供的上下文；通过 replyReceived / errorOccurred 返回结果。
    void sendMessage(const ChatMessages &messages);

    void requestTool(const QString &instruction, const QString &prompt, const QJsonArray &tools);
    void requestToolConversation(const QString &instruction, const ChatMessages &history, const QJsonArray &tools);

signals:
    void toolRequested(const QString &name, const QJsonObject &arguments);
    void replyReceived(const QString &text);
    void errorOccurred(const QString &message);

private:
    QJsonObject createRequestBody(const ChatMessages &messages) const;
    void post(const QJsonObject &body, bool tools);
    void handleFinishedReply(QNetworkReply *reply, bool tools);

    const ModelConfig m_config; // 保存值，避免依赖入口局部配置的生命周期。
    QNetworkAccessManager *m_networkManager;
    int m_activeRequests = 0;
};

} // namespace zoey
