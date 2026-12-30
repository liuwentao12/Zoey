#pragma once

#include "ai/ruletools.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGraphicsItem>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QLabel>
#include <QPushButton>
#include <QPainter>
#include <QPolygonF>
#include <QPen>
#include <QTimeEdit>
#include <QVBoxLayout>
#include <cmath>
#include <functional>

namespace zoey::ui {

// The graph represents exactly one existing Rule, not an independent executor.
// Dragging cards only changes the inspection layout, never execution semantics.
class RuleFlowCard : public QGraphicsRectItem {
public:
    RuleFlowCard(const QString &title,QWidget *body,const QPalette &palette)
        : QGraphicsRectItem(0,0,216,158)
    {
        setFlags(ItemIsMovable|ItemSendsGeometryChanges);
        setBrush(palette.window());
        setPen(QPen(palette.mid().color(),1.5));
        auto *heading=new QGraphicsSimpleTextItem(title,this);
        heading->setBrush(palette.windowText());
        heading->setPos(10,8);
        auto *proxy=new QGraphicsProxyWidget(this);
        proxy->setWidget(body);
        proxy->setGeometry(QRectF(8,33,200,116));
        setCursor(Qt::OpenHandCursor);
    }
    std::function<void()> moved;
protected:
    QVariant itemChange(GraphicsItemChange change,const QVariant &value) override {
        if (change==ItemPositionChange && scene()) {
            const auto p=value.toPointF();
            const auto limits=scene()->sceneRect();
            return QPointF(qBound(limits.left(),p.x(),limits.right()-rect().width()),
                           qBound(limits.top(),p.y(),limits.bottom()-rect().height()));
        }
        if (change==ItemPositionHasChanged && moved) moved();
        return QGraphicsRectItem::itemChange(change,value);
    }
};

class RuleFlowDialog : public QDialog {
public:
    using Validate=std::function<QString(const Rule &)>;
    RuleFlowDialog(const Rule &initial,const ruletools::Catalog &catalog,
                   Validate validate,QWidget *parent=nullptr,bool readOnly=false)
        : QDialog(parent),validate(std::move(validate)),readOnly(readOnly),initialEnabled(initial.enabled)
    {
        setWindowTitle("可视化规则编排");
        resize(780,360);
        auto *layout=new QVBoxLayout(this);
        auto *hint=new QLabel("拖动节点标题可调整查看布局；箭头表示实际执行顺序。修改参数不会立即执行。");
        hint->setWordWrap(true);
        layout->addWidget(hint);
        auto *view=new QGraphicsView(this);
        scene=new QGraphicsScene(0,0,750,215,view);
        view->setScene(scene);
        view->setRenderHint(QPainter::Antialiasing);
        view->setMinimumHeight(230);
        view->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        layout->addWidget(view,1);
        const auto cardBody=[](QWidget *first,QWidget *second) {
            auto *body=new QWidget;
            auto *form=new QVBoxLayout(body);
            form->setContentsMargins(4,4,4,4);
            form->addWidget(first);
            form->addWidget(second);
            form->addStretch();
            return body;
        };
        const auto combo=[](const char *name) {
            auto *box=new QComboBox;
            box->setObjectName(name);
            box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            box->setMinimumContentsLength(8);
            return box;
        };
        kind=combo("flowKind");
        kind->addItems({"每天定时","设备状态变化"});
        time=new QTimeEdit(initial.scheduled()?initial.time:QTime(8,0));
        time->setObjectName("flowTime");
        time->setDisplayFormat("HH:mm");
        source=combo("flowSource");
        source->addItem("无条件",QByteArray());
        for (const auto &id:catalog.sources) source->addItem(id,id.toLatin1());
        state=combo("flowState");
        state->addItems({"开启","关闭"});
        target=combo("flowTarget");
        for (const auto &id:catalog.targets) target->addItem(id,id.toLatin1());
        action=combo("flowAction");
        action->addItems({"打开","关闭"});

        kind->setCurrentIndex(initial.scheduled()?0:1);
        source->setCurrentIndex(source->findData(initial.source));
        state->setCurrentIndex(initial.whenOn?0:1);
        target->setCurrentIndex(target->findData(initial.target));
        action->setCurrentIndex(initial.turnOn?0:1);

        auto *trigger=new RuleFlowCard("01  触发",cardBody(kind,time),palette());
        auto *condition=new RuleFlowCard("02  条件 / 状态",cardBody(source,state),palette());
        auto *output=new RuleFlowCard("03  动作",cardBody(target,action),palette());
        scene->addItem(trigger); trigger->setPos(4,26);
        scene->addItem(condition); condition->setPos(268,26);
        scene->addItem(output); output->setPos(530,26);
        const QPen pen(palette().highlight().color(),2);
        auto *a=scene->addLine(QLineF(),pen);
        auto *b=scene->addLine(QLineF(),pen);
        auto *arrowA=scene->addPolygon(QPolygonF(),pen,palette().highlight());
        auto *arrowB=scene->addPolygon(QPolygonF(),pen,palette().highlight());
        for (auto *item:QList<QGraphicsItem *>{a,b,arrowA,arrowB}) item->setZValue(-1);
        const auto updateLink=[](RuleFlowCard *from,RuleFlowCard *to,
                                 QGraphicsLineItem *line,QGraphicsPolygonItem *arrow) {
            const auto r=from->sceneBoundingRect(), s=to->sceneBoundingRect();
            const QPointF start(r.right(),r.center().y()),end(s.left(),s.center().y());
            line->setLine(QLineF(start,end));
            const auto angle=std::atan2(end.y()-start.y(),end.x()-start.x());
            const auto back=end-QPointF(11*std::cos(angle),11*std::sin(angle));
            const auto offset=QPointF(5*std::sin(angle),-5*std::cos(angle));
            QPolygonF polygon;
            polygon << end << back+offset << back-offset;
            arrow->setPolygon(polygon);
        };
        const auto links=[=] {
            updateLink(trigger,condition,a,arrowA);
            updateLink(condition,output,b,arrowB);
        };
        trigger->moved=condition->moved=output->moved=links;
        links();

        summary=new QLabel;
        summary->setTextFormat(Qt::PlainText);
        summary->setWordWrap(true);
        summary->setObjectName("flowSummary");
        layout->addWidget(summary);
        buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Ok)->setText("确认规则参数");
        buttons->button(QDialogButtonBox::Cancel)->setText("取消");
        if (readOnly) {
            buttons->button(QDialogButtonBox::Ok)->setText("关闭");
            buttons->button(QDialogButtonBox::Cancel)->hide();
        }
        layout->addWidget(buttons);
        for (auto *box:{kind,source,state,target,action})
            connect(box,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{ sync(); });
        connect(time,&QTimeEdit::timeChanged,this,[this]{ sync(); });
        connect(buttons,&QDialogButtonBox::accepted,this,[this]{
            if (sync()) accept();
        });
        connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        sync();
    }

    Rule value() const {
        Rule r;
        if (kind->currentIndex()==0) r.time=time->time();
        r.source=source->currentData().toByteArray();
        r.whenOn=state->currentIndex()==0;
        r.target=target->currentData().toByteArray();
        r.turnOn=action->currentIndex()==0;
        return r;
    }

private:
    bool sync() {
        const auto r=value();
        if (readOnly) {
            for (auto *box:{kind,source,state,target,action}) box->setEnabled(false);
            time->setEnabled(false);
            summary->setText(r.summary()+(initialEnabled?" · 当前已启用（只读）":" · 当前停用（只读）"));
            buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
            return true;
        }
        time->setEnabled(r.scheduled());
        state->setEnabled(!r.source.isEmpty());
        QString error;
        if (source->currentIndex()<0 || target->currentIndex()<0 ||
            (!r.scheduled() && r.source.isEmpty()) || r.target.isEmpty())
            error="请选择有效的触发设备和动作目标。";
        else if (!r.scheduled() && r.source==r.target)
            error="状态联动的来源不能与目标相同。";
        else error=validate(r);
        summary->setText(error.isEmpty()?r.summary()+" · 保存后保持停用":error);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty());
        return error.isEmpty();
    }
    const Validate validate;
    const bool readOnly,initialEnabled;
    QGraphicsScene *scene=nullptr;
    QComboBox *kind=nullptr,*source=nullptr,*state=nullptr,*target=nullptr,*action=nullptr;
    QTimeEdit *time=nullptr;
    QLabel *summary=nullptr;
    QDialogButtonBox *buttons=nullptr;
};
}
