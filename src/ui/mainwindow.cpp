#include "deviceview.h"
#include "directoryview.h"
#include <QTabWidget>
#include <QRegularExpression>
#include "core/archive.h"
#include "markdown.h"
#include <QCheckBox>
#include <QListWidget>
#include <QMessageBox>
#include <QSettings>
#include <QVariant>
#include "mainwindow.h"
#include "theme.h"
#include "visuals.h"
#include "core/appcontroller.h"
#include "core/telemetry.h"
#include "core/voiceservice.h"
#include "voicesetup.h"
#include "ai/modelconfig.h"
#include "modelpanel.h"
#include "rulespage.h"
#include "insightpanel.h"
#include <memory>
#include <QByteArrayList>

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
        ui::ReplyDocument doc;
        content->setTextFormat(Qt::RichText);
        content->setText(doc.render(text));
        content->setOpenExternalLinks(false);
        auto *copy = button({},"copyButton",Icon::Copy);
        copy->setIcon(ui::icon(Icon::Copy,QColor("#519b8c")));
        copy->setFixedSize(42,38);
        copy->setToolTip("复制回复");
        copy->setAccessibleName("复制回复");
        QObject::connect(copy,&QPushButton::clicked,row,[text] { QApplication::clipboard()->setText(text); });
        line->addWidget(copy,0,Qt::AlignTop);
    }
    list->addWidget(row);
}
} // namespace

MainWindow::MainWindow(AppController &controller, QWidget *parent, ModelService *service)
    : QMainWindow(parent)
{
    setWindowTitle("Zoey · 端侧 AI 助手");
    setWindowIcon(QIcon(ui::emblem(48)));
    resize(1080,700);
    auto *root = new QWidget;
    root->setObjectName("root");
    setCentralWidget(root);

    auto *shell = new QHBoxLayout(root);
    shell->setContentsMargins(0,0,0,0);
    shell->setSpacing(0);

    auto *rail = new QWidget;
    rail->setObjectName("rail");
    rail->setFixedWidth(210);
    shell->addWidget(rail);
    auto *side = new QVBoxLayout(rail);
    side->setContentsMargins(16,16,16,14);
    side->setSpacing(5);
    auto *brand = new QHBoxLayout;
    auto *mark = label({});
    mark->setPixmap(ui::emblem(32));
    brand->addWidget(mark);
    brand->addWidget(label("Zoey","brand"));
    brand->addStretch();
    side->addLayout(brand);
    side->addSpacing(8);
    auto *clear = button("  新对话","newConversationButton",Icon::Plus,true);
    clear->setToolTip("清空当前会话和草稿");
    side->addWidget(clear);
    side->addSpacing(4);
    auto *chatNav = button("  AI 助手","nav",Icon::Chat);
    auto *monitor = button("  网关监控","gatewayButton",Icon::Monitor);
    auto *history = button("  历史会话","historyButton",Icon::History);
    auto *devices = button("  设备中心","deviceButton",Icon::Pulse);
    auto *group = new QButtonGroup(this);
    for (auto *b : {chatNav,devices,monitor,history}) {
        b->setCheckable(true);
        group->addButton(b);
        side->addWidget(b);
    }
    chatNav->setChecked(true);
    auto *models = button("  模型管理","modelButton",Icon::Monitor);
    if (service) {
        models->setCheckable(true);
        group->addButton(models);
        side->addWidget(models);
    } else {
        models->setParent(rail);
        models->hide();
    }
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
    auto *selector = new QComboBox;
    if (service) {
        selector->setMaximumWidth(245);
        selector->setMinimumContentsLength(14);
        selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        top->addWidget(selector);
    } else {
        delete selector;
        top->addWidget(label(model,"heading"));
    }
    top->addWidget(label("  /  本地推理"));
    top->addStretch();
    auto *status = label({},"statusLabel");
    status->setWordWrap(true);
    top->addWidget(status);
    auto *toggle = new QPushButton;
    toggle->setObjectName("themeButton");
    toggle->setCursor(Qt::PointingHandCursor);
    top->addWidget(toggle);
    const auto applyTheme = [=](bool dark) {
        root->setStyleSheet(ui::style(dark));
        toggle->setText(dark ? "浅色模式" : "深色模式");
        const QColor ink(dark ? "#a7e6d6" : "#24544e");
        models->setIcon(ui::icon(Icon::Monitor,ink));
        chatNav->setIcon(ui::icon(Icon::Chat,ink));
        monitor->setIcon(ui::icon(Icon::Monitor,ink));
        devices->setIcon(ui::icon(Icon::Pulse,ink));
        history->setIcon(ui::icon(Icon::History,ink));
        for (auto *copy : root->findChildren<QPushButton *>("copyButton"))
            copy->setIcon(ui::icon(Icon::Copy,ink));
    };
    connect(toggle,&QPushButton::clicked,this,[=] {
        QSettings settings;
        const bool dark=!settings.value("ui/dark",false).toBool();
        settings.setValue("ui/dark",dark);
        applyTheme(dark);
    });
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
    auto *voice=new VoiceService(VoiceConfig::environment(),this);
    auto *voiceRow=new QHBoxLayout;
    auto *recordVoice=new QPushButton("开始录音");
    recordVoice->setObjectName("voiceRecord");
    auto *cancelVoice=new QPushButton("取消语音");
    cancelVoice->setObjectName("voiceCancel");
    auto *speakVoice=new QPushButton("朗读回复");
    speakVoice->setObjectName("voiceSpeak");
    auto *voiceSetup=new QPushButton("语音设置");
    voiceSetup->setObjectName("voiceSetup");
    auto *voiceStatus=label(voice->status(),"voiceStatus");
    voiceStatus->setWordWrap(true);
    voiceRow->addWidget(recordVoice);
    voiceRow->addWidget(cancelVoice);
    voiceRow->addWidget(speakVoice);
    voiceRow->addWidget(voiceSetup);
    voiceRow->addWidget(voiceStatus,1);
    body->addLayout(voiceRow);
    auto *actions = new QHBoxLayout;
    auto *quick = button(" 分析网关状态","chip",Icon::Pulse);
    auto *inspect = button(" 查看实时指标","chip",Icon::Monitor);
    actions->addStretch();
    quick->setIcon(ui::icon(Icon::Pulse,QColor("#519b8c")));
    inspect->setIcon(ui::icon(Icon::Monitor,QColor("#519b8c")));
    actions->addWidget(quick);
    actions->addWidget(inspect);
    auto *overview = new QPushButton;
    overview->setObjectName("deviceOverview");
    connect(overview,&QPushButton::clicked,devices,&QPushButton::click);
    actions->addWidget(overview);
    actions->addStretch();
    body->addLayout(actions);
    auto *space = new QWidget;
    body->addWidget(space,1);
    auto *hint = label({});
    body->addWidget(hint,0,Qt::AlignCenter);

    auto *gateway = new QWidget;
    pages->addWidget(gateway);
    auto *insights=new ui::InsightPanel(service ? service->config() : ModelConfig{},
        [=,&controller] { return !controller.isBusy() && voice->mode()==VoiceService::Mode::Idle; },
        [monitor](int count) {
            monitor->setText(count ? QString("  网关监控 · %1").arg(count) : QString("  网关监控"));
        },gateway);
    auto *archive = new Archive(this);
    auto *library = new QWidget;
    pages->addWidget(library);
    const auto broker = qEnvironmentVariable("ZOEY_MQTT_HOST","127.0.0.1")+":"+
        qEnvironmentVariable("ZOEY_MQTT_PORT","1883");
    const QString key = "devices/managed/"+QString::fromLatin1(broker.toUtf8().toHex());
    const bool env = qEnvironmentVariableIsSet("ZOEY_DEVICE_IDS") || qEnvironmentVariableIsSet("ZOEY_DEVICE_ID");
    const bool persist = !env && !qEnvironmentVariableIsSet("ZOEY_SIMULATED");
    const auto config = persist ? QSettings().value(key).toByteArray() :
        qEnvironmentVariableIsSet("ZOEY_DEVICE_IDS") ? qgetenv("ZOEY_DEVICE_IDS") : qgetenv("ZOEY_DEVICE_ID");
    auto ids = std::make_shared<QList<QByteArray>>();
    auto nodes = std::make_shared<QList<Device *>>();
    auto *devicePage = new QTabWidget;
    devicePage->setObjectName("deviceTabs");
    const QString source=qEnvironmentVariableIsSet("ZOEY_SIMULATED") ? "虚拟设备 · " : "MQTT · ";
    const auto summary = [=] {
        int online = 0;
        for (auto *node : *nodes) if (node->online()) ++online;
        const int found = overview->property("fresh").toInt();
        QString text = nodes->isEmpty() ? QString("添加设备") : QString("设备在线 %1/%2").arg(online).arg(nodes->size());
        if (found) text += QString(" · 发现 %1").arg(found);
        overview->setText(text);
    };
    const auto attach = [=](const QByteArray &id) {
        auto *node = new Device(id,this);
        ids->append(id);
        nodes->append(node);
        const auto name = QString::fromLatin1(id);
        auto *view = ui::deviceView(node,service ? service->config() : ModelConfig{});
        const int index = devicePage->insertTab(nodes->size()-1,view,name);
        const auto refresh = [=] {
            devicePage->setTabText(index,name+(node->online() ? " · 在线" : " · 离线"));
            summary();
        };
        connect(node,&Device::changed,devicePage,refresh);
        connect(node,&Device::changed,insights,[=] { insights->observeDevice(name,node->online()); });
        insights->observeDevice(name,node->online());
        connect(node,&Device::result,this,[=](bool ok,const QString &message) {
            if (!node->property("chatPending").toBool()) return;
            node->setProperty("chatPending",false);
            addMessage(list,source+name+" · "+message,ok?"answer":"error");
        });
        refresh();
    };
    for (const auto &id : Device::parseIds(config)) attach(id);
    const auto add = [=](QByteArray id) -> QString {
        if (!Device::validId(id)) return "请输入 1–32 位字母、数字、短横线或下划线。";
        if (ids->contains(id)) return "该设备已添加。";
        if (ids->size()>=16) return "当前最多管理 16 台设备。";
        attach(id);
        if (persist) {
            QByteArrayList saved = *ids;
            QSettings().setValue(key,saved.join(','));
        }
        auto *old = devicePage->widget(devicePage->count()-1);
        devicePage->removeTab(devicePage->count()-1);
        delete old;
        devicePage->addTab(ui::rulesPage(*nodes,service ? service->config() : ModelConfig{},voice),"自动化");
        devicePage->setCurrentIndex(nodes->size()-1);
        return {};
    };
    auto *directory = ui::directoryView(ids,add,[=](int fresh) {
        overview->setProperty("fresh",fresh);
        summary();
    });
    if (!config.isEmpty() && ids->isEmpty())
        directory->layout()->addWidget(new QLabel("设备 ID 配置无效，请检查格式、数量和重复项。"));
    if (env) directory->layout()->addWidget(new QLabel("启动参数指定了设备列表，手动添加仅本次有效。"));
    devicePage->addTab(directory,"自动发现");
    devicePage->addTab(ui::rulesPage(*nodes,service ? service->config() : ModelConfig{},voice),"自动化");
    pages->addWidget(devicePage);
    if (service) {
        auto *panel = ui::modelPanel(service,selector);
        pages->addWidget(panel);
        connect(models,&QPushButton::clicked,this,[=]{ pages->setCurrentWidget(panel); });
    }
    connect(devices,&QPushButton::clicked,this,[=] { pages->setCurrentWidget(devicePage); });
    auto *libraryLayout = new QVBoxLayout(library);
    libraryLayout->setSpacing(12);
    libraryLayout->addWidget(label("历史会话","hero"));
    auto *save = new QCheckBox("在此设备保存后续对话");
    save->setChecked(archive->enabled());
    libraryLayout->addWidget(save);
    auto *notice = label("本地明文保存最近 30 个会话，每个最多 50 轮。关闭后已有记录仍可查看。");
    notice->setWordWrap(true);
    libraryLayout->addWidget(notice);
    auto *entries = new QListWidget;
    entries->setObjectName("sessions");
    libraryLayout->addWidget(entries,1);
    auto *empty = label("暂无记录。开启保存后，成功的问答会显示在这里。");
    empty->setWordWrap(true);
    libraryLayout->addWidget(empty,1,Qt::AlignCenter);
    auto *controls = new QHBoxLayout;
    auto *remove = new QPushButton("删除记录");
    auto *resume = new QPushButton("继续对话");
    resume->setObjectName("resumeButton");
    controls->addWidget(remove);
    controls->addStretch();
    controls->addWidget(resume);
    libraryLayout->addLayout(controls);
    const auto populate = [=] {
        entries->clear();
        for (int i=0;i<archive->count();++i) entries->addItem(archive->summary(i));
        empty->setVisible(!archive->count());
        entries->setVisible(archive->count()>0);
        if (archive->count()) entries->setCurrentRow(0);
    };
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
    panel->addWidget(insights);
    auto *analysis = button(" 分析网关状态","analysisButton",Icon::Pulse,true);
    panel->addWidget(analysis,0,Qt::AlignRight);
    const auto refresh = [metrics,snapshot,insights] {
        const auto s=sampleTelemetry();
        insights->observe(s);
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
        resume->setEnabled(idle && entries->currentRow()>=0);
        remove->setEnabled(idle && entries->currentRow()>=0);
        save->setEnabled(idle);
        const auto mode=voice->mode();
        const bool voiceIdle=mode==VoiceService::Mode::Idle;
        input->setEnabled(voiceIdle || mode==VoiceService::Mode::Speaking);
        send->setEnabled(idle && voiceIdle && !input->text().trimmed().isEmpty());
        const bool chatRecording=mode==VoiceService::Mode::Recording && voice->owner()==chat;
        recordVoice->setText(chatRecording ? "停止录音" : "开始录音");
        recordVoice->setEnabled(chatRecording ||
            (idle && voiceIdle && input->text().trimmed().isEmpty()));
        speakVoice->setEnabled(idle && voiceIdle && !speakVoice->property("reply").toString().isEmpty());
        cancelVoice->setEnabled(!voiceIdle);
        voiceSetup->setEnabled(voiceIdle);
        voiceStatus->setText(voice->status());
        for (auto *b : {analysis,quick}) b->setEnabled(idle && ready && voiceIdle);
    };
    connect(voice,&VoiceService::changed,this,sync);
    connect(voiceSetup,&QPushButton::clicked,this,[=] {
        if (voice->mode()!=VoiceService::Mode::Idle) return;
        ui::VoiceSetupDialog editor(voice->config(),this);
        if (editor.exec()!=QDialog::Accepted) return;
        const auto config=editor.value();
        if (!voice->configure(config)) return;
        if (!config.save()) QMessageBox::warning(this,"本地语音设置","本次已应用，保存失败，请检查配置目录权限。");
    });
    connect(recordVoice,&QPushButton::clicked,this,[=] {
        if (voice->owner()==chat && voice->mode()==VoiceService::Mode::Recording) voice->stopRecording();
        else if (voice->mode()==VoiceService::Mode::Idle) voice->recordFor(chat);
    });
    connect(cancelVoice,&QPushButton::clicked,voice,&VoiceService::cancel);
    connect(speakVoice,&QPushButton::clicked,this,[=] { voice->speak(speakVoice->property("reply").toString()); });
    connect(voice,&VoiceService::transcriptReadyFor,this,[=](QObject *owner,const QString &text) {
        if (owner!=chat || !input->text().isEmpty()) return;
        input->setText(text);
        input->setFocus();
    });
    // A capture is scoped to its initiating page; navigation never transfers it.
    connect(pages,&QStackedWidget::currentChanged,this,[=] { voice->cancel(); });
    connect(devicePage,&QTabWidget::currentChanged,this,[=] {
        if (voice->owner() && voice->owner()!=chat && voice->owner()!=devicePage->currentWidget())
            voice->cancel();
    });
    connect(&controller,&AppController::busyChanged,this,sync);
    connect(&controller,&AppController::statusChanged,this,sync);
    connect(input,&QLineEdit::textChanged,this,sync);
    connect(input,&QLineEdit::returnPressed,send,&QPushButton::click);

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
    connect(send,&QPushButton::clicked,this,[=,&controller] {
        const auto text=input->text().trimmed();
        static const QRegularExpression command(
            QStringLiteral("^(打开设备|关闭设备|设备状态)(?: ([A-Za-z0-9_-]{1,32}))?$"));
        const auto match = command.match(text);
        if (!match.hasMatch()) {
            controller.sendMessage(text);
            return;
        }
        active(true);
        input->clear();
        addMessage(list,text,"user");
        const auto id = match.captured(2).toLatin1();
        const int index = id.isEmpty() && nodes->size() == 1 ? 0 : ids->indexOf(id);
        if (index < 0) {
            addMessage(list,"请指定已配置的设备 ID，未执行操作。","error");
            return;
        }
        auto *node = nodes->at(index);
        const auto prefix = source + QString::fromLatin1(node->id()) + " · ";
        if (match.captured(1) == "设备状态" || !node->available()) {
            addMessage(list,prefix+node->description(),"answer");
            return;
        }
        node->setProperty("chatPending",true);
        addMessage(list,prefix+"已请求设备操作","answer");
        node->request(match.captured(1) == "打开设备");
    });
    connect(&controller,&AppController::messageAccepted,this,[=](const QString &text) {
        active(true);
        if (input->text().trimmed()==text) input->clear();
        addMessage(list,text.startsWith(snapshot->text()+"\n仅根据") ? text.section('\n',0,1) : text,"user");
    });
    connect(&controller,&AppController::replyReceived,this,[=](const QString &text) {
        active(true);
        addMessage(list,text,"answer");
        speakVoice->setProperty("reply",text);
        sync();
    });
    connect(&controller,&AppController::errorOccurred,this,[=](const QString &text) {
        active(true);
        addMessage(list,text,"error");
    });
    connect(clear,&QPushButton::clicked,&controller,&AppController::newConversation);
    connect(&controller,&AppController::conversationCleared,this,[=] {
        voice->cancel();
        speakVoice->setProperty("reply",QString());
        sync();
        for (auto *node : *nodes) node->setProperty("chatPending",false);
        while (auto *item=list->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        input->clear();
        active(false);
        showChat();
    });
    const auto updateHint = [=] {
        hint->setText(archive->enabled() ? "已开启本机历史记录" : "历史保存已关闭");
    };
    connect(entries,&QListWidget::currentRowChanged,this,sync);
    connect(history,&QPushButton::clicked,this,[=] {
        populate();
        pages->setCurrentWidget(library);
    });
    connect(save,&QCheckBox::toggled,this,[=](bool on) {
        archive->setEnabled(on);
        updateHint();
    });
    connect(&controller,&AppController::conversationCleared,this,[=] { archive->reset(); });
    connect(&controller,&AppController::turnCompleted,this,[=](const QString &q,const QString &a) {
        if (!archive->append(q,a)) hint->setText("记录写入失败，请检查本机存储权限");
        if (pages->currentWidget()==library) populate();
    });
    connect(remove,&QPushButton::clicked,this,[=] {
        const auto row=entries->currentRow();
        if (row<0 || QMessageBox::question(this,"删除记录","删除此条本机历史记录？此操作无法撤销。",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        if (!archive->remove(row)) QMessageBox::warning(this,"删除失败","请检查存储权限。");
        populate();
    });
    connect(entries,&QListWidget::itemActivated,resume,&QPushButton::click);
    connect(resume,&QPushButton::clicked,this,[=,&controller] {
        const int row=entries->currentRow();
        if (row<0 || controller.isBusy()) return;
        if ((!input->text().isEmpty() || list->count()) &&
            QMessageBox::question(this,"切换会话","切换将清空当前窗口及草稿。继续吗？",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        controller.newConversation();
        const auto messages=archive->open(row);
        controller.restoreConversation(messages);
        for (const auto &m : messages) {
            const bool user=m.role==ChatMessage::Role::User;
            const bool snapshotMessage=user && m.content.startsWith("网关快照  ") && m.content.contains("\n仅根据这次采样");
            addMessage(list,snapshotMessage ? m.content.section('\n',0,1) : m.content,user?"user":"answer");
        }
        active(!messages.isEmpty());
    });
    updateHint();
    applyTheme(QSettings().value("ui/dark",false).toBool());
    sync();
    showChat();
}
} // namespace zoey
