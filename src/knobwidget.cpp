// SPDX-License-Identifier: MIT
#include "knobwidget.h"
#include "theme.h"

#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <cmath>

KnobWidget::KnobWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(96, 96);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setMouseTracking(true);
}

void KnobWidget::setRange(int mn, int mx, int st) { m_min = mn; m_max = mx; m_step = st; update(); }
void KnobWidget::setValue(int v) {
    int c = std::clamp(v, m_min, m_max);
    // snap to step
    c = m_min + ((c - m_min) / m_step) * m_step;
    if (c != m_value) { m_value = c; emit valueChanged(c); update(); }
}
void KnobWidget::setSuffix(const QString &s) { m_suffix = s; update(); }
void KnobWidget::setTitle(const QString &t) { m_title = t; update(); }
QSize KnobWidget::sizeHint() const { return QSize(96, 96); }

void KnobWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    auto col = theme::widgetColors(theme::defaultName());
    // Use accent colours from theme but allow per-theme override via palette
    QColor accent = col.accent;
    QColor accent2 = col.accent2;
    // Title at top
    p.setPen(col.labelBright);
    QFont titleFont = font(); titleFont.setPointSizeF(8); titleFont.setBold(true); p.setFont(titleFont);
    p.drawText(QRect(0, 0, width(), 14), Qt::AlignHCenter, m_title);

    // Ticks around the dial (270° sweep, -135° .. +135°)
    double cx = width() / 2.0, cy = height() / 2.0 + 4;
    double r = std::min(width(), height() - 28) / 2.0 - 8;
    if (r < 20) r = 20;
    p.setPen(Qt::NoPen);
    for (int i = 0; i <= 10; ++i) {
        double ang = (-135.0 + 27.0 * i) * M_PI / 180.0;
        double x1 = cx + (r + 2) * std::cos(ang), y1 = cy + (r + 2) * std::sin(ang);
        double x2 = cx + (r + (i % 5 == 0 ? 9 : 5)) * std::cos(ang), y2 = cy + (r + (i % 5 == 0 ? 9 : 5)) * std::sin(ang);
        p.setPen(QColor(col.muted));
        p.drawLine(QPointF(x1, y1), QPointF(x2, y2));
    }

    // Outer shadow / glow on hover
    if (m_hover) {
        QColor glow(accent.red(), accent.green(), accent.blue(), m_press ? 130 : 70);
        p.setBrush(glow);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(cx - r - 6, cy - r - 6, (r + 6) * 2, (r + 6) * 2));
    }

    // Dial body: radial gradient, pressed in a touch
    QRadialGradient grad(QPointF(cx - 6, cy - 6), r);
    QColor top = col.panelTop.lighter(m_press ? 110 : 135);
    QColor bot = col.panelBottom.darker(120);
    grad.setColorAt(0, top);
    grad.setColorAt(1, bot);
    p.setBrush(grad);
    p.setPen(QPen(col.panelBorder, m_hover ? 2 : 1));
    p.drawEllipse(QRectF(cx - r, cy - r, r * 2, r * 2));

    // Value arc (accent)
    double frac = m_max > m_min ? double(m_value - m_min) / (m_max - m_min) : 0;
    double startAng = 135.0; // Qt arc angles: 0 at east, CCW
    double spanAng = 270.0 * frac;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(accent, 4, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(cx - r + 3, cy - r + 3, (r - 3) * 2, (r - 3) * 2), startAng, -spanAng);

    // Pointer notch
    double ang = (135.0 - 270.0 * frac) * M_PI / 180.0;
    double px = cx + (r - 6) * std::cos(ang), py = cy + (r - 6) * std::sin(ang);
    p.setPen(QPen(accent2, 3, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(cx + (r - 12) * std::cos(ang), cy + (r - 12) * std::sin(ang)), QPointF(px, py));

    // Value text under the dial
    p.setPen(col.labelBright);
    QFont valFont = font(); valFont.setBold(true); p.setFont(valFont);
    p.drawText(QRect(0, int(cy + r + 2), width(), 16), Qt::AlignHCenter, QString::number(m_value) + m_suffix);
}

void KnobWidget::mousePressEvent(QMouseEvent *e) { m_press = true; m_drag = true; m_dragStartY = e->pos().y(); m_dragStartVal = m_value; grabMouse(); update(); }
void KnobWidget::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag) {
        int dy = m_dragStartY - e->pos().y(); // drag up = increase
        int range = m_max - m_min;
        int delta = int(dy * range / 80.0);
        setValue(m_dragStartVal + delta);
    }
}
void KnobWidget::mouseReleaseEvent(QMouseEvent *) { m_press = false; m_drag = false; releaseMouse(); update(); }
void KnobWidget::wheelEvent(QWheelEvent *e) { int d = e->angleDelta().y() > 0 ? m_step : -m_step; setValue(m_value + d); e->accept(); }
void KnobWidget::enterEvent(QEnterEvent *e) { m_hover = true; QWidget::enterEvent(e); update(); }
void KnobWidget::leaveEvent(QEvent *e) { m_hover = false; if (!m_drag) m_press = false; QWidget::leaveEvent(e); update(); }
