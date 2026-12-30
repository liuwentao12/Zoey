#pragma once

#include "ai/aiclient.h"
#include <QElapsedTimer>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

namespace zoey::ui {

// A real request to the active local model, with no Device/Automation access.
// The result proves only this tool protocol exchange, not model accuracy.
class ToolCheck : public QWidget {
public:
    explicit ToolCheck(const ModelConfig &config,QWidget *parent=nullptr)
        : QWidget(parent),config(config)
    {
        auto *layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        button=new QPushButton("检查当前模型工具调用");
        button->setObjectName("modelToolCheck");
        status=new QLabel("仅检查本地模型工具协议，不操作任何设备。");
        status->setObjectName("modelToolStatus");
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        layout->addWidget(button);
        layout->addWidget(status);
        client=new AiClient(config,this);
        connect(button,&QPushButton::clicked,this,[this]{ start(); });
        connect(client,&AiClient::toolRequested,this,[this](const QString &name,const QJsonObject &args) {
            if (!running) return;
            const bool valid=name=="zoey_tool_check" && args.size()==2 &&
                args.value("nonce").isString() && args.value("nonce").toString()==nonce &&
                args.value("ok").isBool() && args.value("ok").toBool();
            complete(valid?"自检通过：返回完整且正确的结构化工具参数。仅证明本次工具协议兼容。":
                "自检未通过：工具名或参数不匹配。请检查模型模板与工具能力。");
        });
        connect(client,&AiClient::errorOccurred,this,[this](const QString &error) {
            if (running) complete("自检未通过："+error);
        });
        auto *timer=new QTimer(this);
        connect(timer,&QTimer::timeout,this,[this]{ sync(); });
        timer->start(250);
        sync();
    }

private:
    bool ready() const {
        const auto &rt=*config.runtime;
        return !running && rt.managed && rt.ready && rt.profile.tools &&
            !rt.benchmarking && rt.requests==0;
    }
    void sync() {
        button->setEnabled(ready());
        const auto &rt=*config.runtime;
        button->setToolTip(!rt.ready?"请先加载本地模型":
            !rt.profile.tools?"请启用设备工具并保存加载":
            running || rt.requests || rt.benchmarking?"等待当前模型任务":"发送只读自检请求");
        if (!running && !testedModel.isEmpty() && rt.id!=testedModel)
            status->setText("模型已切换；此前自检仅适用于 "+testedModel+"。请重新检查。");
    }
    void start() {
        if (!ready()) return;
        running=true;
        testedModel=config.runtime->id;
        nonce=QString::fromLatin1(QUuid::createUuid().toRfc4122().toHex().left(12));
        elapsed.start();
        status->setText("正在检查 "+testedModel+" 的实际工具响应…");
        sync();
        const QJsonObject properties{
            {"nonce",QJsonObject{{"type","string"},{"enum",QJsonArray{nonce}}}},
            {"ok",QJsonObject{{"type","boolean"}}}
        };
        const QJsonObject parameters{{"type","object"},{"properties",properties},
            {"required",QJsonArray{"nonce","ok"}},{"additionalProperties",false}};
        const QJsonObject function{{"name","zoey_tool_check"},
            {"description","返回当前工具协议测试标记，不执行操作。"},{"parameters",parameters}};
        client->requestTool("仅调用 zoey_tool_check 一次，以用户给出的标记作为 nonce，ok 为 true。不要输出普通聊天文字。",
            "工具调用自检标记："+nonce,
            QJsonArray{QJsonObject{{"type","function"},{"function",function}}});
    }
    void complete(const QString &text) {
        running=false;
        status->setText(testedModel+" · "+QString::number(elapsed.elapsed())+" ms · "+text);
        sync();
    }
    const ModelConfig config;
    QPushButton *button=nullptr;
    QLabel *status=nullptr;
    AiClient *client=nullptr;
    bool running=false;
    QString nonce,testedModel;
    QElapsedTimer elapsed;
};
}
