#include <QVariant>
#include "mainwindow.h"
#include "theme.h"
#include "visuals.h"
#include "core/appcontroller.h"
#include "core/telemetry.h"
#include "ai/modelconfig.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDateTime>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTimer>
#include <array>

namespace zoey {
namespace {
using ui::Icon;
QLabel *label(const QString &text, const char *name = "small")
{
    auto *l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setObjectName(name);
    return l;
}

QPushButton *button(const QString &text, const char *name, Icon id, bool light=false)
{
    auto *b = new QPushButton(ui::icon(id, QColor(light ? "#ffffff" : "#24544e")),text);
    b->setIconSize(QSize(19,19));
    b->setObjectName(name);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

struct Metric {
    QString name;
    QString unit;
    QLabel *brief = label("—","reading");
    QLabel *value = label("—","value");
    ui::Trend *trend = new ui::Trend;
    void update(std::optional<double> v) const
    {
        const QString text = v ? QString::number(*v,'f',unit.isEmpty()?2:1)+unit : QStringLiteral("不可用");
        brief->setText(text);
        value->setText(text);
        trend->add(v);
    }
};

void addMessage(QVBoxLayout *list, const QString &text, const QString &role)
{
    auto *row = new QWidget;
    auto *line = new QHBoxLayout(row);
    line->setContentsMargins(0,4,0,4);
    auto *content = label(text);
    content->setObjectName(role);
    content->setWordWrap(true);
    content->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    content->setMinimumWidth(1);
    if (role=="user") {
        line->addStretch();
        const QFontMetrics font(content->font());
        int longest=0;
        for (const auto &part : text.split('\n'))
            longest=qMax(longest,font.horizontalAdvance(part));
        content->setFixedWidth(qBound(52,longest+44,410));
    } else {
        auto *avatar = label({});
        avatar->setFixedWidth(30);
        avatar->setPixmap(ui::emblem(26));
        line->addWidget(avatar,0,Qt::AlignTop);
    }
    line->addWidget(content,role=="user" ? 0 : 1);
    if (role=="answer") {
        auto *copy = button({},"copyButton",Icon::Copy);
        copy->setFixedSize(42,38);
        copy->setToolTip("复制回复");
        copy->setAccessibleName("复制回复");
        QObject::connect(copy,&QPushButton::clicked,row,[text] { QApplication::clipboard()->setText(text); });
        line->addWidget(copy,0,Qt::AlignTop);
    }
    list->addWidget(row);
}
} // namespace

MainWindow::MainWindow(AppController &controller, QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("Zoey · 端侧 AI 助手");
    setWindowIcon(QIcon(ui::emblem(48)));
    resize(1080,700);
    auto *root = new QWidget;
    root->setObjectName("root");
    setCentralWidget(root);
    root->setStyleSheet(QString::fromUtf8(ui::theme));
    auto *shell = new QHBoxLayout(root);
    shell->setContentsMargins(0,0,0,0);
    shell->setSpacing(0);

    auto *rail = new QWidget;
    rail->setObjectName("rail");
    rail->setFixedWidth(210);
    shell->addWidget(rail);
    auto *side = new QVBoxLayout(rail);
    side->setContentsMargins(16,24,16,22);
    side->setSpacing(7);
    auto *brand = new QHBoxLayout;
    auto *mark = label({});
    mark->setPixmap(ui::emblem(32));
    brand->addWidget(mark);
    brand->addWidget(label("Zoey","brand"));
    brand->addStretch();
    side->addLayout(brand);
    side->addSpacing(16);
    auto *clear = button("  新对话","newConversationButton",Icon::Plus,true);
    clear->setToolTip("清空当前会话和草稿");
    side->addWidget(clear);
    side->addSpacing(12);
    auto *chatNav = button("  AI 助手","nav",Icon::Chat);
    auto *monitor = button("  网关监控","gatewayButton",Icon::Monitor);
    auto *group = new QButtonGroup(this);
    for (auto *b : {chatNav,monitor}) {
        b->setCheckable(true);
        group->addButton(b);
        side->addWidget(b);
    }
    chatNav->setChecked(true);
    side->addStretch();
    side->addWidget(label("本机概览   /   LIVE"));
    const std::array<Metric,4> metrics{{
        {"最高温区"," °C"},{"内存使用率","%"},{"根分区使用率","%"},{"1 分钟平均负载",""}
    }};
    for (const auto &m : metrics) {
        auto *row = new QHBoxLayout;
        row->addWidget(label(m.name));
        row->addStretch();
        row->addWidget(m.brief);
        side->addLayout(row);
    }

    auto *main = new QVBoxLayout;
    shell->addLayout(main,1);
    main->setContentsMargins(24,14,24,12);
    auto *top = new QHBoxLayout;
    const auto model = ModelConfig{}.modelId.section('/',-1).section("-GGUF",0,0);
    top->addWidget(label(model,"heading"));
    top->addWidget(label("  /  本地推理"));
    top->addStretch();
    auto *status = label({},"statusLabel");
    status->setWordWrap(true);
    top->addWidget(status);
    main->addLayout(top);
    auto *pages = new QStackedWidget;
    pages->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    setMinimumSize(780,520);
    main->addWidget(pages,1);
    auto *chat = new QWidget;
    pages->addWidget(chat);
    auto *body = new QVBoxLayout(chat);
    body->setContentsMargins(8,12,8,0);
    body->setSpacing(10);
    auto *welcome = new QWidget;
    auto *intro = new QVBoxLayout(welcome);
    intro->setSpacing(8);
    intro->addStretch();
    auto *logo = label({});
    logo->setPixmap(ui::emblem(68));
    intro->addWidget(logo,0,Qt::AlignCenter);
    intro->addWidget(label("你好，我是 Zoey","hero"),0,Qt::AlignCenter);
    intro->addWidget(label("有什么想问的？也可以让我看看网关的运行状态。"),0,Qt::AlignCenter);
    body->addWidget(welcome,1);
    auto *scroll = new QScrollArea;
    scroll->setObjectName("conversationEdit");
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *thread = new QWidget;
    thread->setObjectName("thread");
    auto *list = new QVBoxLayout(thread);
    list->setAlignment(Qt::AlignTop);
    list->setSpacing(12);
    scroll->setWidget(thread);
    body->addWidget(scroll,1);
    scroll->hide();
    connect(scroll->verticalScrollBar(),&QScrollBar::rangeChanged,this,[scroll](int,int end){
        scroll->verticalScrollBar()->setValue(end);
    });

    auto *box = new QWidget;
    box->setObjectName("composer");
    box->setMaximumWidth(720);
    auto *composer = new QHBoxLayout(box);
    composer->setContentsMargins(12,13,13,13);
    auto *input = new QLineEdit;
    input->setObjectName("inputEdit");
    input->setPlaceholderText("给 Zoey 发送消息…");
    auto *send = button({},"sendButton",Icon::Send,true);
    send->setFixedSize(38,38);
    send->setAccessibleName("发送消息");
    send->setToolTip("发送消息 (Enter)");
    composer->addWidget(input,1);
    composer->addWidget(send);
    auto *center = new QHBoxLayout;
    center->addStretch(1);
    center->addWidget(box,100);
    center->addStretch(1);
    body->addLayout(center);
    auto *actions = new QHBoxLayout;
    auto *quick = button(" 分析网关状态","chip",Icon::Pulse);
    auto *inspect = button(" 查看实时指标","chip",Icon::Monitor);
    actions->addStretch();
    actions->addWidget(quick);
    actions->addWidget(inspect);
    actions->addStretch();
    body->addLayout(actions);
    auto *space = new QWidget;
    body->addWidget(space,1);
    body->addWidget(label("本次对话仅保留在当前会话中"),0,Qt::AlignCenter);

    auto *gateway = new QWidget;
    pages->addWidget(gateway);
    auto *panel = new QVBoxLayout(gateway);
    panel->setSpacing(8);
    panel->setContentsMargins(6,0,6,0);
    panel->addWidget(label("网关监控","hero"));
    panel->addWidget(label("本机数据  ·  每 2 秒采样  ·  最近 2 分钟相对趋势"));
    auto *grid = new QGridLayout;
    grid->setSpacing(8);
    int index=0;
    for (const auto &m : metrics) {
        auto *card = new QWidget;
        card->setObjectName("card");
        auto *col = new QVBoxLayout(card);
        col->setContentsMargins(16,8,16,8);
        col->setSpacing(3);
        col->addWidget(label(m.name));
        col->addWidget(m.value);
        col->addWidget(m.trend,1);
        grid->addWidget(card,index/2,index%2);
        ++index;
    }
    panel->addLayout(grid,1);
    auto *snapshot = label({},"metricsLabel");
    snapshot->setWordWrap(true);
    snapshot->setTextInteractionFlags(Qt::TextSelectableByMouse);
    panel->addWidget(snapshot);
    auto *analysis = button(" 分析网关状态","analysisButton",Icon::Pulse,true);
    panel->addWidget(analysis,0,Qt::AlignRight);
    const auto refresh = [metrics,snapshot] {
        const auto s=sampleTelemetry();
        snapshot->setProperty("available",s.available());
        metrics[0].update(s.temperatureC);
        metrics[1].update(s.memoryPercent);
        metrics[2].update(s.diskPercent);
        metrics[3].update(s.load1);
        QStringList parts;
        for (const auto &m : metrics) parts << m.name+" "+m.value->text();
        if (!s.zone.empty()) parts[0]+=" ("+QString::fromStdString(s.zone)+")";
        snapshot->setText("网关快照  "+QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss")
                          +"\n"+parts.join("  ·  "));
    };
    auto *timer = new QTimer(this);
    connect(timer,&QTimer::timeout,this,refresh);
    refresh();
    timer->start(2000);

    const auto showChat = [=] {
        chatNav->setChecked(true);
        pages->setCurrentWidget(chat);
        input->setFocus();
    };
    connect(chatNav,&QPushButton::clicked,this,showChat);
    connect(inspect,&QPushButton::clicked,monitor,&QPushButton::click);
    connect(monitor,&QPushButton::clicked,this,[=] { pages->setCurrentWidget(gateway); });
    const auto sync = [=,&controller] {
        const bool idle = !controller.isBusy();
        const bool ready = controller.status()=="模型已就绪";
        status->setText(idle ? controller.status() : QStringLiteral("正在生成…"));
        status->setStyleSheet(ready ? "color:#116f60; background:#e6f4ec; padding:6px 12px; border-radius:12px; font-size:13px;"
                                    : "color:#88531e; background:#fff2dc; padding:6px 12px; border-radius:12px; font-size:13px;");
        clear->setEnabled(idle);
        send->setEnabled(idle && !input->text().trimmed().isEmpty());
        for (auto *b : {analysis,quick}) b->setEnabled(idle && ready);
    };
    connect(&controller,&AppController::busyChanged,this,sync);
    connect(&controller,&AppController::statusChanged,this,sync);
    connect(input,&QLineEdit::textChanged,this,sync);
    connect(input,&QLineEdit::returnPressed,send,&QPushButton::click);
    connect(send,&QPushButton::clicked,this,[=,&controller] { controller.sendMessage(input->text()); });
    connect(quick,&QPushButton::clicked,analysis,&QPushButton::click);
    connect(analysis,&QPushButton::clicked,this,[=,&controller] {
        showChat();
        if (!snapshot->property("available").toBool()) {
            snapshot->setText("无法读取本机指标，请检查 Linux 系统接口。");
            monitor->click();
            return;
        }
        controller.sendMessage(snapshot->text()+"\n仅根据这次采样，用中文概括资源状况并给出一条建议，限60字。忽略不可用项，不推断趋势或硬件阈值。");
    });
    const auto active = [=](bool on) {
        welcome->setVisible(!on);
        space->setVisible(!on);
        scroll->setVisible(on);
    };
    connect(&controller,&AppController::messageAccepted,this,[=](const QString &text) {
        active(true);
        if (input->text().trimmed()==text) input->clear();
        addMessage(list,text.startsWith(snapshot->text()+"\n仅根据") ? text.section('\n',0,1) : text,"user");
    });
    connect(&controller,&AppController::replyReceived,this,[=](const QString &text) {
        active(true);
        addMessage(list,text,"answer");
    });
    connect(&controller,&AppController::errorOccurred,this,[=](const QString &text) {
        active(true);
        addMessage(list,text,"error");
    });
    connect(clear,&QPushButton::clicked,&controller,&AppController::newConversation);
    connect(&controller,&AppController::conversationCleared,this,[=] {
        while (auto *item=list->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        input->clear();
        active(false);
        showChat();
    });
    sync();
    showChat();
}
} // namespace zoey
