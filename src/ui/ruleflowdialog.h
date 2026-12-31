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

// The graph represents one rule with independent fan-out actions, not a second executor.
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
        : QDialog(parent),validate(std::move(validate)),readOnly(readOnly),initialEnabled(initial.enabled),
          targetIds(catalog.targets),sourceIds(catalog.sources)
    {
        setWindowTitle("可视化规则编排");
        resize(780,360);
        auto *layout=new QVBoxLayout(this);
        auto *hint=new QLabel("拖动节点标题调整布局；附加状态条件全部满足才执行；动作相互独立，不保证先后。修改不会立即执行。");
        hint->setWordWrap(true);
        layout->addWidget(hint);
        view=new QGraphicsView(this);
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
        if (readOnly && !initial.source.isEmpty() && source->findData(initial.source)<0)
            source->addItem(QString::fromLatin1(initial.source),initial.source);
        state=combo("flowState");
        state->addItems({"开启","关闭"});
        target=combo("flowTarget");
        for (const auto &id:catalog.targets) target->addItem(id,id.toLatin1());
        if (readOnly && !initial.target.isEmpty() && target->findData(initial.target)<0)
            target->addItem(QString::fromLatin1(initial.target),initial.target);
        action=combo("flowAction");
        action->addItems({"打开","关闭"});

        kind->setCurrentIndex(initial.scheduled()?0:1);
        source->setCurrentIndex(source->findData(initial.source));
        state->setCurrentIndex(initial.whenOn?0:1);
        target->setCurrentIndex(target->findData(initial.target));
        action->setCurrentIndex(initial.turnOn?0:1);

        auto *trigger=new RuleFlowCard("01  触发",cardBody(kind,time),palette());
        condition=new RuleFlowCard("02  条件 / 状态",cardBody(source,state),palette());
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
        baseLinks=[=] {
            updateLink(trigger,condition,a,arrowA);
            updateLink(lastCondition(),output,b,arrowB);
        };
        trigger->moved=output->moved=[this]{refreshLinks();};
        condition->moved=[this]{refreshLinks();};
        baseLinks();
        auto *actionsRow=new QHBoxLayout;
        addAction=new QPushButton("添加动作节点");
        addAction->setObjectName("flowAddAction");
        removeAction=new QPushButton("移除末尾动作");
        removeAction->setObjectName("flowRemoveAction");
        actionsRow->addWidget(addAction);
        actionsRow->addWidget(removeAction);
        addGuard=new QPushButton("添加 AND 条件");
        addGuard->setObjectName("flowAddGuard");
        removeGuard=new QPushButton("移除末尾条件");
        removeGuard->setObjectName("flowRemoveGuard");
        actionsRow->addWidget(addGuard);
        actionsRow->addWidget(removeGuard);
        actionsRow->addStretch();
        layout->addLayout(actionsRow);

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
        for (const auto &c:initial.additionalConditions) appendGuard(c);
        for (const auto &a:initial.additionalActions) appendAction(a);
        connect(addGuard,&QPushButton::clicked,this,[this]{
            if (!this->readOnly && guards.size()<Rule::MaxAdditionalConditions) {
                appendGuard({});
                view->ensureVisible(guards.last().card);
                sync();
            }
        });
        connect(removeGuard,&QPushButton::clicked,this,[this]{
            if (this->readOnly || guards.isEmpty()) return;
            const auto last=guards.takeLast();
            last.card->moved={};
            delete last.line;
            delete last.arrow;
            delete last.card;
            refreshLinks();
            sync();
        });
        connect(addAction,&QPushButton::clicked,this,[this]{
            if (!this->readOnly && extras.size()+1<Rule::MaxActions) {
                appendAction({});
                view->ensureVisible(extras.last().card);
                sync();
            }
        });
        connect(removeAction,&QPushButton::clicked,this,[this]{
            if (this->readOnly || extras.isEmpty()) return;
            const auto last=extras.takeLast();
            last.card->moved={};
            delete last.line;
            delete last.arrow;
            delete last.card;
            refreshLinks();
            sync();
        });
        sync();
    }

    ~RuleFlowDialog() override {
        for (auto *item:scene->items())
            if (auto *card=dynamic_cast<RuleFlowCard *>(item)) card->moved={};
    }

    Rule value() const {
        Rule r;
        if (kind->currentIndex()==0) r.time=time->time();
        r.source=source->currentData().toByteArray();
        r.whenOn=state->currentIndex()==0;
        r.target=target->currentData().toByteArray();
        r.turnOn=action->currentIndex()==0;
        for (const auto &a:extras)
            r.additionalActions.append({a.target->currentData().toByteArray(),a.action->currentIndex()==0});
        for (const auto &c:guards)
            r.additionalConditions.append({c.source->currentData().toByteArray(),c.state->currentIndex()==0});
        return r;
    }

private:
    struct ActionCard {
        RuleFlowCard *card;
        QComboBox *target,*action;
        QGraphicsLineItem *line;
        QGraphicsPolygonItem *arrow;
    };
    struct GuardCard {
        RuleFlowCard *card;
        QComboBox *source,*state;
        QGraphicsLineItem *line;
        QGraphicsPolygonItem *arrow;
    };
    RuleFlowCard *lastCondition() const {
        return guards.isEmpty()?condition:guards.last().card;
    }
    static void updateLink(RuleFlowCard *from,RuleFlowCard *to,
                                 QGraphicsLineItem *line,QGraphicsPolygonItem *arrow) {
            const auto r=from->sceneBoundingRect(), s=to->sceneBoundingRect();
            const auto delta=s.center()-r.center();
            const bool vertical=std::abs(delta.y())>std::abs(delta.x());
            const QPointF start=vertical?QPointF(r.center().x(),delta.y()>0?r.bottom():r.top()):
                QPointF(delta.x()>0?r.right():r.left(),r.center().y());
            const QPointF end=vertical?QPointF(s.center().x(),delta.y()>0?s.top():s.bottom()):
                QPointF(delta.x()>0?s.left():s.right(),s.center().y());
            line->setLine(QLineF(start,end));
            const auto angle=std::atan2(end.y()-start.y(),end.x()-start.x());
            const auto back=end-QPointF(11*std::cos(angle),11*std::sin(angle));
            const auto offset=QPointF(5*std::sin(angle),-5*std::cos(angle));
            QPolygonF polygon;
            polygon << end << back+offset << back-offset;
            arrow->setPolygon(polygon);
    }
    void refreshLinks() {
        baseLinks();
        auto *previous=condition;
        for (const auto &c:guards) {
            updateLink(previous,c.card,c.line,c.arrow);
            previous=c.card;
        }
        for (const auto &a:extras) updateLink(previous,a.card,a.line,a.arrow);
    }
    void appendGuard(const RuleCondition &initial) {
        auto *body=new QWidget;
        auto *form=new QVBoxLayout(body);
        form->setContentsMargins(4,4,4,4);
        auto *sourceBox=new QComboBox;
        sourceBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        sourceBox->setMinimumContentsLength(8);
        auto *stateBox=new QComboBox;
        const auto number=guards.size()+1;
        sourceBox->setObjectName("flowGuardSource"+QString::number(number));
        stateBox->setObjectName("flowGuardState"+QString::number(number));
        for (const auto &id:sourceIds) sourceBox->addItem(id,id.toLatin1());
        if (readOnly && !initial.source.isEmpty() && sourceBox->findData(initial.source)<0)
            sourceBox->addItem(QString::fromLatin1(initial.source),initial.source);
        sourceBox->setCurrentIndex(sourceBox->findData(initial.source));
        stateBox->addItems({"开启","关闭"});
        stateBox->setCurrentIndex(initial.whenOn?0:1);
        form->addWidget(sourceBox);
        form->addWidget(stateBox);
        form->addStretch();
        auto *card=new RuleFlowCard(QString("AND 条件 %1").arg(number),body,palette());
        const auto y=26+180*number;
        scene->setSceneRect(0,0,750,qMax(scene->sceneRect().height(),qreal(y+174)));
        scene->addItem(card);
        card->setPos(268,y);
        const QPen pen(palette().highlight().color(),2);
        auto *line=scene->addLine(QLineF(),pen);
        auto *arrow=scene->addPolygon(QPolygonF(),pen,palette().highlight());
        line->setZValue(-1);
        arrow->setZValue(-1);
        guards.append({card,sourceBox,stateBox,line,arrow});
        if (guards.size()==1 && height()<540) resize(width(),540);
        card->moved=[this]{refreshLinks();};
        connect(sourceBox,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{sync();});
        connect(stateBox,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{sync();});
        refreshLinks();
    }
    void appendAction(const RuleAction &initial) {
        auto *body=new QWidget;
        auto *form=new QVBoxLayout(body);
        form->setContentsMargins(4,4,4,4);
        auto *targetBox=new QComboBox;
        auto *actionBox=new QComboBox;
        targetBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        targetBox->setMinimumContentsLength(8);
        const auto number=extras.size()+2;
        targetBox->setObjectName("flowTarget"+QString::number(number));
        actionBox->setObjectName("flowAction"+QString::number(number));
        for (const auto &id:targetIds) targetBox->addItem(id,id.toLatin1());
        if (readOnly && !initial.target.isEmpty() && targetBox->findData(initial.target)<0)
            targetBox->addItem(QString::fromLatin1(initial.target),initial.target);
        targetBox->setCurrentIndex(targetBox->findData(initial.target));
        actionBox->addItems({"打开","关闭"});
        actionBox->setCurrentIndex(initial.turnOn?0:1);
        form->addWidget(targetBox);
        form->addWidget(actionBox);
        form->addStretch();
        auto *card=new RuleFlowCard(QString("动作 %1").arg(number),body,palette());
        const auto y=26+180*(number-1);
        scene->setSceneRect(0,0,750,qMax(scene->sceneRect().height(),qreal(y+174)));
        scene->addItem(card);
        card->setPos(530,y);
        const QPen pen(palette().highlight().color(),2);
        auto *line=scene->addLine(QLineF(),pen);
        auto *arrow=scene->addPolygon(QPolygonF(),pen,palette().highlight());
        line->setZValue(-1);
        arrow->setZValue(-1);
        extras.append({card,targetBox,actionBox,line,arrow});
        if (extras.size()==1 && height()<540) resize(width(),540);
        card->moved=[this]{refreshLinks();};
        connect(targetBox,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{sync();});
        connect(actionBox,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{sync();});
        refreshLinks();
    }
    bool sync() {
        const auto r=value();
        addAction->setEnabled(!readOnly && extras.size()+1<Rule::MaxActions && targetIds.size()>extras.size()+1);
        removeAction->setEnabled(!readOnly && !extras.isEmpty());
        addGuard->setEnabled(!readOnly && guards.size()<Rule::MaxAdditionalConditions &&
            sourceIds.size()>guards.size()+(r.source.isEmpty()?0:1));
        removeGuard->setEnabled(!readOnly && !guards.isEmpty());
        if (readOnly) {
            for (auto *box:{kind,source,state,target,action}) box->setEnabled(false);
            for (const auto &a:extras) { a.target->setEnabled(false); a.action->setEnabled(false); }
            for (const auto &c:guards) { c.source->setEnabled(false); c.state->setEnabled(false); }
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
        else {
            QSet<QByteArray> seen;
            for (const auto &a:r.actions()) {
                if (a.target.isEmpty() || seen.contains(a.target) || (!r.scheduled() && r.source==a.target)) {
                    error="请选择不同的有效目标；状态联动的来源不能与任何目标相同。";
                    break;
                }
                seen.insert(a.target);
            }
            QSet<QByteArray> conditions;
            if (!r.source.isEmpty()) conditions.insert(r.source);
            for (const auto &c:r.additionalConditions) {
                if (c.source.isEmpty() || conditions.contains(c.source)) {
                    error="请选择不同的条件设备，不能重复主触发或其他条件。";
                    break;
                }
                conditions.insert(c.source);
            }
            if (error.isEmpty()) error=validate(r);
        }
        summary->setText(error.isEmpty()?r.summary()+" · 保存后保持停用":error);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty());
        return error.isEmpty();
    }
    const Validate validate;
    const bool readOnly,initialEnabled;
    const QStringList targetIds,sourceIds;
    QList<ActionCard> extras;
    QList<GuardCard> guards;
    RuleFlowCard *condition=nullptr;
    std::function<void()> baseLinks;
    QPushButton *addAction=nullptr,*removeAction=nullptr,*addGuard=nullptr,*removeGuard=nullptr;
    QGraphicsView *view=nullptr;
    QGraphicsScene *scene=nullptr;
    QComboBox *kind=nullptr,*source=nullptr,*state=nullptr,*target=nullptr,*action=nullptr;
    QTimeEdit *time=nullptr;
    QLabel *summary=nullptr;
    QDialogButtonBox *buttons=nullptr;
};
}
