#pragma once

#include <QDir>
#include <QFile>
#include <QSettings>
#include <memory>
#include <QString>
#include <QUrl>
#include <QtGlobal>

namespace zoey {

// 进程启动与 HTTP 请求共享的参数。当前由 main 创建，尚不读取 JSON 配置文件。
struct ModelProfile {
    int context = 8192, threads = 4, tokens = 128;
    double temperature = 0.7;
    bool thinking = false, tools = true;
};

struct ModelRuntime {
    QString id;
    ModelProfile profile;
    int requests = 0;
    bool benchmarking = false, managed = false, ready = false;
};

struct ModelConfig
{
    QString modelId = QStringLiteral("Qwen/Qwen3-4B-GGUF:Q4_K_M");
    std::shared_ptr<ModelRuntime> runtime = std::make_shared<ModelRuntime>();
    QString folder = QDir::home().filePath("ZoeyModels");
    QStringList files() const {
        QStringList result;
        const QDir dir(folder);
        for (const auto &name : dir.entryList({"*.gguf"}, QDir::Files | QDir::Readable | QDir::NoSymLinks, QDir::Name)) {
            QFile file(dir.filePath(name));
            if (name.startsWith("mmproj") || name.contains("-of-") || name.contains(QChar(0xfffd))) continue;
            if (file.open(QIODevice::ReadOnly) && file.read(4) == "GGUF") result.append(name);
        }
        return result;
    }
    static ModelProfile profile(const QString &name) {
        QSettings s;
        s.beginGroup("profiles/" + (name.isEmpty() ? QString("default") : name));
        ModelProfile p;
        p.context = qBound(2048,s.value("context",8192).toInt(),65536);
        p.threads = qBound(1,s.value("threads",4).toInt(),64);
        p.tokens = qBound(16,s.value("tokens",128).toInt(),p.context/2);
        p.temperature = qBound(0.,s.value("temperature",0.7).toDouble(),2.);
        p.thinking = s.value("thinking",false).toBool();
        p.tools = s.value("tools",true).toBool();
        return p;
    }
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 8080;
    QString llamaDirectory = QDir::homePath() + QStringLiteral("/llama.cpp");

    int contextSize = 8192; // 服务上下文容量，单位为 token。
    int maxTokens = 128; // 单次回复的 token 上限。
    int maxHistoryTurns = 8; // 多轮对话保留的完整轮次数。
    int maxConversationBytes = 4096; // 消息内容的 UTF-8 字节预算，非精确 token 计数。
    int requestTimeoutMs = 180000; // HTTP 传输无数据活动时的超时，单位为毫秒。
    int healthTimeoutMs = 2000;
    int healthRetryIntervalMs = 1000;

    // /health 检查服务是否就绪；/v1/chat/completions 用于对话。
    // 使用 QUrl 分别设置各部分，避免进程地址与客户端 URL 各自硬编码。
    QUrl endpoint(const QString &path) const
    {
        QUrl url;
        url.setScheme(QStringLiteral("http"));
        url.setHost(host);
        url.setPort(port);
        url.setPath(path);
        return url;
    }
};

} // namespace zoey
