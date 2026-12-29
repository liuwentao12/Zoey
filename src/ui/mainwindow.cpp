#include "mainwindow.h"
#include "core/appcontroller.h"

#include "core/telemetry.h"

#include <QDateTime>
#include <QTimer>
#include <QStringList>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

namespace zoey {

MainWindow::MainWindow(AppController &controller, QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Zoey · 边缘 AI 网关"));
    resize(880, 540);

    // 控件和安装到窗口的布局由 Qt 父子关系管理，不需要手动 delete。
    auto *centralWidget = new QWidget(this);
    auto *layout = new QVBoxLayout(centralWidget);
    auto *titleLabel = new QLabel(QStringLiteral("Zoey   /   边缘 AI 网关"), centralWidget);
    titleLabel->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: bold;"));
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(12);
    auto *statusLabel = new QLabel(controller.status(), centralWidget);
    auto *conversationEdit = new QPlainTextEdit(centralWidget);
    auto *inputEdit = new QLineEdit(centralWidget);
    auto *sendButton = new QPushButton(QStringLiteral("发送"), centralWidget);
    auto *newConversationButton = new QPushButton(QStringLiteral("新对话"), centralWidget);
    auto *inputLayout = new QHBoxLayout;
    inputLayout->addWidget(inputEdit);
    inputLayout->addWidget(sendButton);
    inputLayout->addWidget(newConversationButton);
    inputEdit->setPlaceholderText(QStringLiteral("输入消息..."));
    conversationEdit->setReadOnly(true);
    conversationEdit->appendPlainText(QStringLiteral("这里将显示对话记录："));

    statusLabel->setObjectName(QStringLiteral("statusLabel"));
    inputEdit->setObjectName(QStringLiteral("inputEdit"));
    sendButton->setObjectName(QStringLiteral("sendButton"));
    newConversationButton->setObjectName(QStringLiteral("newConversationButton"));
    conversationEdit->setObjectName(QStringLiteral("conversationEdit"));

    auto *header = new QHBoxLayout;
    header->addWidget(titleLabel);
    header->addStretch();
    header->addWidget(statusLabel);
    layout->addLayout(header);

    auto *metrics = new QLabel(centralWidget);
    metrics->setObjectName(QStringLiteral("metricsLabel"));
    metrics->setTextFormat(Qt::PlainText);
    metrics->setWordWrap(true);
    metrics->setStyleSheet(QStringLiteral(
        "background: #103748; color: #e2f7f3; padding: 14px; border-radius: 8px; font-size: 16px;"));
    layout->addWidget(metrics);
    auto *analysis = new QPushButton(QStringLiteral("分析网关状态"), centralWidget);
    analysis->setObjectName(QStringLiteral("analysisButton"));
    auto *actions = new QHBoxLayout;
    actions->addWidget(new QLabel(QStringLiteral("本机采样 · 每 2 秒刷新 · 分析时保留快照"), centralWidget));
    actions->addStretch();
    actions->addWidget(analysis);
    layout->addLayout(actions);

    const auto refresh = [metrics]() {
        const auto sample = sampleTelemetry();
        const auto format = [](std::optional<double> value, const QString &unit, int decimals = 1) {
            return value ? QString::number(*value, 'f', decimals) + unit : QStringLiteral("不可用");
        };
        const QStringList readings{
            QStringLiteral("最高温区 ") + format(sample.temperatureC, QStringLiteral(" °C"))
                + (sample.zone.empty() ? QString() : QStringLiteral(" (") +
                   QString::fromStdString(sample.zone) + QStringLiteral(")")),
            QStringLiteral("内存使用率 ") + format(sample.memoryPercent, QStringLiteral("%")),
            QStringLiteral("根分区使用率 ") + format(sample.diskPercent, QStringLiteral("%")),
            QStringLiteral("1 分钟平均负载 ") + format(sample.load1, QString(), 2)
        };
        metrics->setText(QStringLiteral("网关快照  ") +
            QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) +
            QStringLiteral("\n") + readings.join(QStringLiteral("    |    ")));
        return sample.available();
    };
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [refresh]() { refresh(); });
    refresh();
    timer->start(2000);
    connect(analysis, &QPushButton::clicked, this, [refresh, metrics, conversationEdit, &controller]() {
        if (!refresh()) {
            conversationEdit->appendPlainText(QStringLiteral("无法读取本机指标，请检查 Linux 系统接口。"));
            return;
        }
        controller.sendMessage(metrics->text() + QStringLiteral(
            "\n仅根据这次真实采样，用中文概括资源状况并给出一条建议，限60字。"
            "忽略不可用项，不推断趋势或未提供的硬件阈值。"));
    });
    layout->addWidget(conversationEdit);
    layout->addLayout(inputLayout);
    setCentralWidget(centralWidget);

    // 忙碌时临时显示生成提示；服务状态仍由控制器保存，生成结束后恢复显示。
    const auto updateUi = [analysis, statusLabel, sendButton, newConversationButton, &controller]() {
        const bool busy = controller.isBusy();
        analysis->setEnabled(!busy && controller.status() == QStringLiteral("模型已就绪"));
        sendButton->setEnabled(!busy);
        newConversationButton->setEnabled(!busy);
        sendButton->setText(busy ? QStringLiteral("生成中...") : QStringLiteral("发送"));
        statusLabel->setText(busy ? QStringLiteral("正在生成...") : controller.status());
    };

    // this 是连接的 context：窗口关闭并销毁后，这些回调会自动断开。
    connect(&controller, &AppController::busyChanged, this, updateUi);
    connect(&controller, &AppController::statusChanged, this, updateUi);
    connect(inputEdit, &QLineEdit::returnPressed, sendButton, &QPushButton::click);
    connect(sendButton, &QPushButton::clicked,
            this, [inputEdit, &controller]() {
        controller.sendMessage(inputEdit->text());
    });
    connect(&controller, &AppController::messageAccepted,
            this, [inputEdit, conversationEdit](const QString &message) {
        // Core 接受消息后才更新界面；过长或被忽略的输入保留在输入框。
        conversationEdit->appendPlainText(QStringLiteral("你：") + message);
        if (inputEdit->text().trimmed() == message)
            inputEdit->clear();
    });
    connect(newConversationButton, &QPushButton::clicked,
            &controller, &AppController::newConversation);
    connect(&controller, &AppController::conversationCleared,
            this, [inputEdit, conversationEdit]() {
        inputEdit->clear();
        conversationEdit->clear();
        conversationEdit->appendPlainText(QStringLiteral("这里将显示对话记录："));
    });
    connect(&controller, &AppController::replyReceived,
            this, [conversationEdit](const QString &text) {
        conversationEdit->appendPlainText(QStringLiteral("Zoey：") + text);
    });

    connect(&controller, &AppController::errorOccurred,
            this, [conversationEdit](const QString &message) {
        conversationEdit->appendPlainText(QStringLiteral("错误：") + message);
    });
    // 控制器可能在窗口创建前已经进入忙碌状态，不能只等待下一次信号。
    updateUi();
}

} // namespace zoey
