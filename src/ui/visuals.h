#pragma once
#include <QPainter>
#include <QPainterPath>
#include <QIcon>
#include <QWidget>
#include <optional>
#include <deque>

namespace zoey {
namespace ui {

// Draw at twice the logical size so the same assets stay crisp on HiDPI screens.
inline QPixmap emblem(int size)
{
    QPixmap pix(size*2, size*2);
    pix.setDevicePixelRatio(2);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(size/2., size/2.);
    p.scale(size/80., size/80.);
    p.setPen(Qt::NoPen);
    for (int i=0; i<10; ++i) {
        p.setBrush(QColor::fromHsv(158+i*2, 184, 114+i*9));
        p.drawRoundedRect(QRectF(-5,-39,10,29),5,5);
        p.rotate(36);
    }
    return pix;
}

enum class Icon { Chat, Monitor, Plus, Send, Pulse, History, Copy };
inline QIcon icon(Icon id, QColor ink = QColor("#24544e"))
{
    QPixmap pix(44,44);
    pix.setDevicePixelRatio(2);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink,1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    QPainterPath path;
    switch (id) {
    case Icon::Chat:
        path.moveTo(5,16); path.cubicTo(-1,10,4,3,11,3);
        path.cubicTo(22,3,23,18,11,18); path.lineTo(9,18);
        path.lineTo(4,20); path.closeSubpath(); break;
    case Icon::Monitor:
        p.drawRoundedRect(QRectF(2,3,18,13),3,3);
        p.drawLine(11,16,11,19); p.drawLine(7,19,15,19); break;
    case Icon::Plus:
        p.drawLine(4,11,18,11); p.drawLine(11,4,11,18); break;
    case Icon::Send:
        p.drawLine(11,18,11,4); path.moveTo(4,11); path.lineTo(11,4); path.lineTo(18,11); break;
    case Icon::Pulse:
        path.moveTo(1,11); path.lineTo(6,11); path.lineTo(9,4);
        path.lineTo(13,18); path.lineTo(16,11); path.lineTo(21,11); break;
    case Icon::History:
        p.drawEllipse(QRectF(2,2,18,18));
        p.drawLine(11,6,11,11); p.drawLine(11,11,15,13); break;
    case Icon::Copy:
        p.drawRoundedRect(QRectF(8,8,11,12),2,2);
        path.moveTo(5,15); path.lineTo(3,15); path.lineTo(3,3); path.lineTo(14,3); path.lineTo(14,5); break;
    }
    p.drawPath(path);
    return QIcon(pix);
}

class Trend : public QWidget
{
public:
    Trend() { setMinimumHeight(24); }
    void add(std::optional<double> value)
    {
        samples.push_back(value);
        if (samples.size()>60) samples.pop_front();
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#e3eeeb"),1,Qt::DashLine));
        for (int i=0;i<3;++i) p.drawLine(0,5+i*(height()-10)/2,width(),5+i*(height()-10)/2);
        double peak=1;
        for (auto v:samples) if (v) peak=qMax(peak,qAbs(*v));
        std::optional<QPointF> last;
        p.setPen(QPen(QColor("#128675"),2.3,Qt::SolidLine,Qt::RoundCap));
        for (int i=0;i<int(samples.size());++i) {
            if (!samples[i]) { last.reset(); continue; }
            const QPointF point(width()-4-(samples.size()-1-i)*(width()-8)/59.,
                                height()-6-qMax(0.,*samples[i])*(height()-12)/peak);
            if (last) p.drawLine(*last,point);
            else p.drawPoint(point);
            last=point;
        }
        if (last) { p.setBrush(QColor("#128675")); p.drawEllipse(*last,3,3); }
    }
private:
    std::deque<std::optional<double>> samples;
};
} // namespace ui
} // namespace zoey
