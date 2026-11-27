// SPDX-License-Identifier: MIT
#include "windowglow.h"
#include "audioengine.h"

#include <QApplication>
#include <QColor>
#include <QDateTime>
#include <QEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRadialGradient>
#include <QRegion>
#include <QTimer>

#include <algorithm>
#include <cmath>

WindowGlow::WindowGlow(QWidget *host, audio::AudioEngine *engine, QWidget *parent)
    : QWidget(parent)
    , m_host(host)
    , m_engine(engine)
    , m_t0(QDateTime::currentMSecsSinceEpoch())
{
    // A CHILD of the main window: moves and resizes with it automatically.
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, false);
    setFocusPolicy(Qt::NoFocus);
    setObjectName(QStringLiteral("WindowGlow"));
    setGeometry(host ? host->rect() : rect());

    m_timer = new QTimer(this);
    m_timer->setInterval(33);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, [this] {
        const float current = m_engine ? m_engine->outputLevel() : 0.0f;
        m_level = current > m_level ? current : std::max(current, m_level * 0.94f);
        update();
    });

    if (m_host) m_host->installEventFilter(this);
    m_timer->start();
    hide(); // applyGlowSettings() restores the saved mode; no startup flash
}

WindowGlow::~WindowGlow()
{
    m_timer->stop();
    if (m_host) m_host->removeEventFilter(this);
}

QStringList WindowGlow::modeNames()
{
    return {QStringLiteral("Off"), QStringLiteral("Snake"), QStringLiteral("Christmas lights"),
            QStringLiteral("Neon chase"), QStringLiteral("Rainbow"), QStringLiteral("Pulse"),
            QStringLiteral("Breath"), QStringLiteral("Sound reactive"), QStringLiteral("Theme")};
}

void WindowGlow::setMode(Mode mode)
{
    m_mode = mode;
    setVisible(mode != Off);
    if (mode != Off) { syncGeometry(); raise(); }
    update();
}
void WindowGlow::setIntensity(int percent) { m_intensity = std::clamp(percent, 0, 100); update(); }
void WindowGlow::setThickness(int pixels) { m_thickness = std::clamp(pixels, 2, 40); update(); }
void WindowGlow::setSpeed(int percent) { m_speed = std::clamp(percent, 0, 100); update(); }

bool WindowGlow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_host) {
        switch (event->type()) {
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Polish:
            syncGeometry();
            raise();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void WindowGlow::syncGeometry()
{
    if (!m_host) return;
    if (geometry() != m_host->rect()) setGeometry(m_host->rect());
    raise();
}

double WindowGlow::framePerimeter() const
{
    const double w = width() - m_pad;
    const double h = height() - m_pad;
    const double r = std::min<double>(m_corner, std::min(w, h) / 3.0);
    return 2.0 * ((w - 2 * r) + (h - 2 * r)) + 2.0 * 3.141592653589793 * r;
}

QPointF WindowGlow::pointOnFrame(double distance) const
{
    const double w = width() - m_pad;
    const double h = height() - m_pad;
    const double r = std::min<double>(m_corner, std::min(w, h) / 3.0);
    const double halfPi = 1.5707963267948966;
    const double arc = halfPi * r;
    const double top = w - 2 * r;
    const double side = h - 2 * r;
    const double total = 2 * (top + side) + 4 * arc;
    if (total <= 0) return QPointF(width() / 2.0, height() / 2.0);

    double d = std::fmod(distance, total);
    if (d < 0) d += total;
    const double x0 = m_pad / 2.0;
    const double y0 = m_pad / 2.0;

    if (d < top) return QPointF(x0 + r + d, y0);
    d -= top;
    if (d < arc) { double a = -halfPi + d / r; return QPointF(x0 + w - r + r * std::cos(a), y0 + r + r * std::sin(a)); }
    d -= arc;
    if (d < side) return QPointF(x0 + w, y0 + r + d);
    d -= side;
    if (d < arc) { double a = d / r; return QPointF(x0 + w - r + r * std::cos(a), y0 + h - r + r * std::sin(a)); }
    d -= arc;
    if (d < top) return QPointF(x0 + w - r - d, y0 + h);
    d -= top;
    if (d < arc) { double a = halfPi + d / r; return QPointF(x0 + r + r * std::cos(a), y0 + h - r + r * std::sin(a)); }
    d -= arc;
    if (d < side) return QPointF(x0, y0 + h - r - d);
    d -= side;
    double a = 3 * halfPi + std::clamp(d, 0.0, arc) / r;
    return QPointF(x0 + r + r * std::cos(a), y0 + r + r * std::sin(a));
}

void WindowGlow::paintEvent(QPaintEvent *)
{
    if (m_mode == Off || !m_host) return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // CRITICAL: clip to the annulus OUTSIDE the host window. The glow must
    // never paint over the app's own controls (previous version did).
    const QRect hostRect(m_pad, m_pad, width() - m_pad * 2, height() - m_pad * 2);
    QRegion annulus(rect());
    annulus = annulus.subtracted(QRegion(hostRect));
    p.setClipRegion(annulus);

    const double secs = (QDateTime::currentMSecsSinceEpoch() - m_t0) / 1000.0;
    const double rate = 0.35 + m_speed / 100.0 * 2.6;
    const double strength = m_intensity / 100.0;
    const double perimeter = framePerimeter();

    QRectF frame(m_pad / 2.0, m_pad / 2.0, width() - m_pad, height() - m_pad);
    QPainterPath framePath;
    framePath.addRoundedRect(frame, m_corner, m_corner);

    auto drawBulb = [&](const QPointF &pos, double radius, const QColor &color, double alpha) {
        QColor c = color;
        c.setAlphaF(std::clamp(alpha, 0.0, 1.0));
        QRadialGradient g(pos, radius * 2.6);
        g.setColorAt(0.0, QColor(c.red(), c.green(), c.blue(), c.alpha()));
        g.setColorAt(0.35, QColor(c.red(), c.green(), c.blue(), int(c.alpha() * 0.55)));
        g.setColorAt(1.0, QColor(c.red(), c.green(), c.blue(), 0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(pos, radius * 2.6, radius * 2.6);
        p.setBrush(c.lighter(140));
        p.drawEllipse(pos, radius * 0.55, radius * 0.55);
    };

    switch (m_mode) {
    case Snake: {
        // A bright glowing "snake" head with a fading segmented tail running
        // around the frame — snake-game movement, neon/futuristic colouring.
        const double head = std::fmod(secs * 260.0 * rate, perimeter);
        const int segments = 22;
        const double spacing = std::max(6.0, frame.width() / 80.0);
        // Dark track underneath (subtle)
        p.setPen(QPen(QColor(40, 60, 90, 70), m_thickness + 4));
        p.drawPath(framePath);
        for (int i = segments; i >= 0; --i) {
            const double d1 = head - i * spacing;
            const double d2 = head - (i + 1) * spacing;
            const QPointF a = pointOnFrame(d1);
            const QPointF b = pointOnFrame(d2);
            const float fade = 1.0f - float(i) / float(segments + 1);
            const int hue = int(std::fmod(185 + secs * 70 + i * 7, 360.0));
            QColor col = QColor::fromHsl(hue, 95, 55 + int(20 * fade));
            // Wide soft glow layers then the bright core.
            for (int layer = 2; layer >= 0; --layer) {
                QColor glow = col;
                glow.setAlphaF(strength * fade * (layer == 0 ? 0.95 : 0.18 / layer));
                const double w = (m_thickness * (0.5 + fade)) * (layer == 0 ? 1.0 : 1.0 + layer * 2.2);
                p.setPen(QPen(glow, w, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(a, b);
            }
        }
        drawBulb(pointOnFrame(head), m_thickness * 1.5,
                 QColor::fromHsl(int(std::fmod(185 + secs * 70, 360.0)), 100, 70), strength);
        break;
    }
    case Christmas: {
        // String of coloured bulbs blinking out of phase, like a tree garland.
        p.setPen(QPen(QColor(20, 70, 35, 180), 2));
        p.drawPath(framePath);
        static const QColor palette[] = {
            QColor(255, 60, 60), QColor(60, 255, 90), QColor(255, 210, 60),
            QColor(80, 160, 255), QColor(255, 100, 220), QColor(90, 255, 230)
        };
        const int count = std::max(12, int(perimeter / 55));
        for (int i = 0; i < count; ++i) {
            const double d = perimeter * i / count;
            const QColor base = palette[i % 6];
            const double blink = 0.45 + 0.55 * (0.5 + 0.5 * std::sin(secs * 4.0 * rate + i * 0.9));
            drawBulb(pointOnFrame(d), std::max(3.0, m_thickness * 0.7),
                     base, strength * blink);
        }
        break;
    }
    case Neon:
    case Rainbow:
    case Pulse:
    case Breath:
    case Reactive:
    case Theme: {
        double levelBoost = 1.0;
        int hue = int(std::fmod(secs * 70 * rate, 360.0));
        double amp = 1.0;
        switch (m_mode) {
        case Neon: hue = 190; amp = 0.8; break;
        case Pulse: hue = 320; amp = 0.4 + 0.6 * (0.5 + 0.5 * std::sin(secs * 3 * rate)); break;
        case Breath: hue = 270; amp = 0.3 + 0.7 * (0.5 + 0.5 * std::sin(secs * 0.9 * rate)); break;
        case Reactive:
            hue = int(std::fmod(secs * 50 * rate + m_level * 220, 360.0));
            amp = 0.15 + 1.7 * m_level;
            levelBoost = 0.5 + m_level;
            break;
        case Theme:
            hue = QApplication::palette().highlight().color().hue();
            if (hue < 0) hue = 190;
            amp = 0.7 + 0.3 * m_level;
            break;
        default: break;
        }
        for (int layer = 4; layer >= 0; --layer) {
            QLinearGradient grad(frame.topLeft(), frame.bottomRight());
            const int h1 = (hue + layer * 16) % 360;
            const int h2 = (hue + 110 + layer * 12) % 360;
            QColor c1 = QColor::fromHsl(h1, 90, 60);
            QColor c2 = QColor::fromHsl(h2, 90, 60);
            const int alpha = int(74 * strength * amp * levelBoost / (1 + layer * 0.75));
            c1.setAlpha(alpha); c2.setAlpha(alpha);
            grad.setColorAt(0.0, c1);
            grad.setColorAt(0.5, QColor::fromHsl((h1 + h2) / 2 % 360, 90, 62).lighter(120));
            grad.setColorAt(1.0, c2);
            const double spread = layer * m_thickness * 0.8;
            QPainterPath path;
            path.addRoundedRect(frame.adjusted(-spread, -spread, spread, spread),
                                m_corner + layer * 2, m_corner + layer * 2);
            p.setPen(QPen(QBrush(grad), std::max(1.0, m_thickness * (1.0 - layer * 0.14))));
            p.drawPath(path);
        }
        break;
    }
    default:
        break;
    }
}
