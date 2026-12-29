#pragma once
#include "devices/device.h"
#include <QPainter>
#include <QPainterPath>
#include <QElapsedTimer>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QDateTime>
#include <functional>
#include <memory>
#include <QVariant>

namespace zoey::ui {
class LinkCanvas : public QWidget {
public:
    LinkCanvas(Device *source,Device *target) : a(source), b(target) {
        setMinimumHeight(238);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        connect(&timer,&QTimer::timeout,this,[this] {
            update();
            if (pulse.elapsed()>1250) timer.stop();
        });
        for (auto *node : {a,b}) connect(node,&Device::changed,this,[this]{ update(); });
    }
    void animate() { pulse.start(); timer.start(25); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int w=width(), h=height(), cy=h/2-8;
        QLinearGradient bg(0,0,w,h);
        bg.setColorAt(0,QColor("#102733"));
        bg.setColorAt(1,QColor("#093d3b"));
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(rect(),20,20);
        p.setPen(QColor(144,230,211,45));
        for (int x=18;x<w-8;x+=18)
            for (int y=18;y<h-8;y+=18) p.drawPoint(x,y);
        const QColor mint("#69ebbd"), blue("#85c9ff"), pale("#d9f2ec");
        auto text = [&](QRect area,QString s,int size,QColor color,bool bold=false,int align=Qt::AlignCenter) {
            QFont f=font(); f.setPixelSize(size); f.setBold(bold); p.setFont(f);
            p.setPen(color); p.drawText(area,align,s);
        };
        text({22,13,w-44,24},"MQTT    /    LOCAL",13,mint,true,Qt::AlignLeft|Qt::AlignVCenter);
        const int online=int(a->online())+int(b->online());
        text({22,13,w-44,24},QString("%1 / 2   在线").arg(online),13,pale,false,Qt::AlignRight|Qt::AlignVCenter);
        const int dx=w/3;
        const int xs[]={w/2-dx,w/2,w/2+dx};
        const int radius=qMin(45,qMin(h/7,dx/4));
        for (int i=0;i<2;++i) {
            const int left=xs[i]+radius+10, right=xs[i+1]-radius-10;
            p.setPen(QPen(QColor("#497978"),2,Qt::DashLine));
            p.drawLine(left,cy,right,cy);
            p.setPen(QPen(mint,2));
            p.drawLine(right-7,cy-5,right,cy);
            p.drawLine(right-7,cy+5,right,cy);
            text({left-15,cy-32,right-left+30,22},i?"下发指令":"状态上报",13,pale);
            if (pulse.isValid()) {
                const qreal progress=pulse.elapsed()/600.0-i;
                if (progress>=0 && progress<=1) {
                    p.setBrush(mint);
                    p.drawEllipse(QPointF(left+(right-left)*progress,cy),5,5);
                }
            }
        }
        for (int i=0;i<3;++i) {
            const int x=xs[i];
            auto *node=i==0?a:b;
            const bool lit=i==1 || (node->online() && node->powered());
            const auto color=i==1?blue:lit?mint:QColor("#99b6bd");
            p.setBrush(QColor(color.red(),color.green(),color.blue(),lit?26:9));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPoint(x,cy),radius+8,radius+8);
            p.setPen(QPen(color,2));
            p.drawEllipse(QPoint(x,cy),radius,radius);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(color,3,Qt::SolidLine,Qt::RoundCap));
            if (i==1) {
                for (int j=-1;j<=1;++j) {
                    p.drawLine(x-16,cy+j*11,x+16,cy+j*11);
                    p.setBrush(QColor("#103a46"));
                    p.drawEllipse(QPoint(x+(j==0?7:-7),cy+j*11),4,4);
                }
            } else {
                p.drawArc(x-15,cy-14,30,30,130*16,280*16);
                p.drawLine(x,cy-18,x,cy);
            }
            const int y=cy+radius+13;
            text({x-76,y,152,27},i==1?"Zoey":QString::fromLatin1(node->id()),19,pale,true);
            const auto status = !node->online() ? "等待上线" : node->powered() ? "已开启" : "已关闭";
            text({x-76,y+27,152,23},i==1?"本地规则引擎":status,14,color);
        }
    }
private:
    Device *a,*b;
    QTimer timer;
    QElapsedTimer pulse;
};

inline QWidget *showcasePage(Device *a,Device *b,std::function<void()> rules)
{
    auto *page=new QWidget;
    auto *layout=new QVBoxLayout(page);
    layout->setContentsMargins(0,8,0,0);
    layout->setSpacing(14);
    auto *row=new QHBoxLayout;
    auto *title=new QLabel("设备联动");
    title->setObjectName("hero");
    row->addWidget(title);
    auto *tag=new QLabel("虚拟节点  /  本地演示");
    tag->setObjectName("small");
    row->addWidget(tag);
    row->addStretch();
    auto *edit=new QPushButton("查看自动化规则");
    edit->setObjectName("chip");
    QObject::connect(edit,&QPushButton::clicked,page,rules);
    row->addWidget(edit);
    layout->addLayout(row);
    auto *canvas=new LinkCanvas(a,b);
    layout->addWidget(canvas,1);
    auto *action=new QPushButton;
    action->setObjectName("demoAction");
    auto *controls=new QHBoxLayout;
    auto *message=new QLabel("切换 alpha，观察 beta 是否跟随。");
    message->setObjectName("demoSummary");
    message->setWordWrap(true);
    controls->addWidget(message,1);
    controls->addWidget(action);
    layout->addLayout(controls);
    auto *card=new QWidget;
    card->setObjectName("card");
    auto *box=new QVBoxLayout(card);
    box->setContentsMargins(20,14,20,14);
    auto *heading=new QLabel("最近事件");
    heading->setObjectName("heading");
    box->addWidget(heading);
    QList<QLabel *> lines;
    for (int i=0;i<4;++i) {
        auto *line=new QLabel("—");
        line->setTextFormat(Qt::PlainText);
        if (i>0) line->setObjectName("small");
        lines.append(line);
        box->addWidget(line);
    }
    layout->addWidget(card);
    const auto log=[=](const QString &detail){
        for (int i=lines.size()-1;i>0;--i) lines[i]->setText(lines[i-1]->text());
        lines.first()->setText(QTime::currentTime().toString("HH:mm:ss.zzz")+"     "+detail);
    };
    auto *deadline=new QTimer(page);
    deadline->setSingleShot(true);
    struct Run { bool target=false, sourceAck=false, targetAck=false; QElapsedTimer clock; };
    auto run=std::make_shared<Run>();
    const auto refresh=[=]{
        action->setEnabled(a->available() && b->available() && !deadline->isActive());
        action->setText(a->powered() ? "关闭 alpha" : "开启 alpha");
    };
    for (auto *node : {a,b}) {
        const auto name=QString::fromLatin1(node->id());
        QObject::connect(node,&Device::changed,page,[=]{
            const int value=!node->online()?-1:int(node->powered());
            const auto key=node==a?"alphaState":"betaState";
            if (!page->property(key).isValid() || page->property(key).toInt()!=value) {
                page->setProperty(key,value);
                log(name+(value<0?"  ·  离线":value?"  ·  状态上报 ON":"  ·  状态上报 OFF"));
                if (node==a && deadline->isActive() && value==int(run->target)) canvas->animate();
            }
            refresh();
        });
        QObject::connect(node,&Device::result,page,[=](bool ok,const QString &detail){
            log(name+"  ·  "+detail);
            if (!deadline->isActive()) return;
            if (!ok || node->powered()!=run->target) {
                deadline->stop();
                message->setText(name+" · "+detail);
            } else {
                if (node==a) run->sourceAck=true;
                else run->targetAck=true;
                if (run->sourceAck && run->targetAck) {
                    deadline->stop();
                    message->setText(QString("联动完成  ·  2 条回执  ·  %1 ms").arg(run->clock.elapsed()));
                }
            }
            refresh();
        });
    }
    QObject::connect(deadline,&QTimer::timeout,page,[=]{
        message->setText("未收齐回执，请核对节点状态和联动规则。");
        refresh();
    });
    QObject::connect(action,&QPushButton::clicked,page,[=]{
        if (!a->available() || !b->available()) return;
        run->target=!a->powered();
        run->sourceAck=run->targetAck=false;
        run->clock.start();
        message->setText("等待节点确认…");
        log(run->target?"请求开启 alpha":"请求关闭 alpha");
        deadline->start(6000);
        refresh();
        a->request(run->target);
    });
    refresh();
    return page;
}
}
