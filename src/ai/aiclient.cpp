#include "aiclient.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace zoey {

AiClient::AiClient(const ModelConfig &config, QObject *parent)
    : QObject(parent),
      m_config(config),
      m_networkManager(new QNetworkAccessManager(this))
{
    // NetworkAccessManager 是 Qt 子对象，由客户端析构时统一释放。
}

AiClient::~AiClient()
{
    // A device enrollment can rebuild the automation page while a draft request is pending.
    // The page-owned manager cancels it during destruction; release the shared runtime slots.
    m_config.runtime->requests -= m_activeRequests;
}

void AiClient::sendMessage(const ChatMessages &messages)
{
    post(createRequestBody(messages), false);
}

void AiClient::requestTool(const QString &instruction, const QString &prompt, const QJsonArray &tools)
{
    requestToolConversation(instruction,{{ChatMessage::Role::User,prompt}},tools);
}

void AiClient::requestToolConversation(const QString &instruction, const ChatMessages &history, const QJsonArray &tools)
{
    auto body = createRequestBody(history);
    auto messages = body.value("messages").toArray();
    messages.prepend(QJsonObject{{"role", "system"}, {"content", instruction}});
    body["messages"] = messages;
    body["tools"] = tools;
    body["tool_choice"] = "auto";
    body["parallel_tool_calls"] = false;
    body["temperature"] = 0;
    // Short, bounded structured calls should not consume their output budget
    // on a thinking trace. Keep normal chat's profile intact.
    body["max_tokens"] = qBound(256,body.value("max_tokens").toInt(),512);
    body["chat_template_kwargs"] = QJsonObject{{"enable_thinking",false}};
    post(body, true);
}

void AiClient::post(const QJsonObject &body, bool tools)
{
    auto &rt = *m_config.runtime;
    if (rt.benchmarking) { emit errorOccurred("模型测速中，请稍后再试"); return; }
    if (rt.managed && (!rt.ready || (tools && !rt.profile.tools))) {
        emit errorOccurred(rt.ready ? "当前模型未启用工具" : "模型尚未就绪");
        return;
    }
    ++rt.requests;
    ++m_activeRequests;
    QNetworkRequest request{m_config.endpoint(QStringLiteral("/v1/chat/completions"))};
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(m_config.requestTimeoutMs);

    const QByteArray requestData =
        QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply *reply = m_networkManager->post(request, requestData);

    // this 作为回调 context：客户端销毁后不会再执行该回调。
    connect(reply, &QNetworkReply::finished, this, [this, reply, tools]() {
        --m_config.runtime->requests;
        --m_activeRequests;
        handleFinishedReply(reply, tools);
    });
}

QJsonObject AiClient::createRequestBody(const ChatMessages &messages) const
{
    QJsonArray jsonMessages;
    for (const ChatMessage &message : messages) {
        QJsonObject jsonMessage;
        jsonMessage["role"] = message.role == ChatMessage::Role::User
            ? QStringLiteral("user") : QStringLiteral("assistant");
        jsonMessage["content"] = message.content;
        jsonMessages.append(jsonMessage);
    }

    QJsonObject body;
    const auto &rt = *m_config.runtime;
    body["model"] = rt.managed ? rt.id : m_config.modelId;
    if (rt.managed) body["temperature"] = rt.profile.temperature;
    body["messages"] = jsonMessages;
    body["stream"] = false;
    body["max_tokens"] = rt.managed ? rt.profile.tokens : m_config.maxTokens;

    // 通过 llama-server 的模板参数请求关闭 Qwen thinking，保持当前回复方式。
    QJsonObject templateOptions;
    templateOptions["enable_thinking"] = rt.managed && rt.profile.thinking;
    body["chat_template_kwargs"] = templateOptions;
    return body;
}

void AiClient::handleFinishedReply(QNetworkReply *reply, bool tools)
{
    // finished 回调中不直接 delete；提前安排释放，下面的错误分支也不会遗漏。
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        QString error = reply->errorString();
        const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status>0) error=QString("HTTP %1 · ").arg(status)+error;
        const auto details=QJsonDocument::fromJson(reply->readAll()).object().value("error");
        const auto message=(details.isObject()?details.toObject().value("message").toString():details.toString()).simplified().left(160);
        if (!message.isEmpty()) error+=" · "+message;
        qWarning().noquote() << error;
        emit errorOccurred(error);
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        emit errorOccurred(QStringLiteral("无法解析模型返回的 JSON"));
        return;
    }

    const QJsonArray choices = document.object().value("choices").toArray();
    if (choices.isEmpty()) {
        emit errorOccurred(QStringLiteral("模型返回结果缺少 choices"));
        return;
    }

    const QJsonObject messageObject = choices.at(0).toObject().value("message").toObject();
    if (tools) {
        const auto choice = choices.first().toObject();
        const auto calls = messageObject.value("tool_calls").toArray();
        const auto reason = choice.value("finish_reason").toString();
        if (reason=="length") {
            emit errorOccurred("工具输出被截断（输出长度或上下文限制），请简化意图并检查模型模板。");
            return;
        }
        if (choices.size()==1 && calls.isEmpty()) {
            emit errorOccurred("模型未返回工具调用，请检查是否支持工具调用的 GGUF 聊天模板。");
            return;
        }
        if (choices.size() != 1 || calls.size() != 1 ||
            (reason != "tool_calls" && reason != "stop")) {
            emit errorOccurred("需要一个完整的工具调用，请明确单个操作或检查模型模板。");
            return;
        }
        const auto call = calls.first().toObject();
        const auto function = call.value("function").toObject();
        const auto name = function.value("name").toString();
        const auto raw = function.value("arguments").toString().toUtf8();
        const auto args = QJsonDocument::fromJson(raw);
        if (call.value("type").toString() != "function" || name.isEmpty() ||
            raw.size() > 1024 || !args.isObject()) {
            emit errorOccurred("工具调用格式无效。");
            return;
        }
        emit toolRequested(name, args.object());
        return;
    }
    const QJsonValue content = messageObject.value("content");
    if (!content.isString()) {
        emit errorOccurred(QStringLiteral("模型返回结果缺少回复文字"));
        return;
    }

    // 每次请求只有一个结果信号，控制器据此解除忙碌状态。
    emit replyReceived(content.toString());
}

} // namespace zoey
