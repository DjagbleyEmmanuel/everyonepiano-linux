// SPDX-License-Identifier: MIT
#include "pianokeyboardwidget.h"
#include "keymap.h"
#include "theme.h"

#include <QLinearGradient>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kFirstNote = 21; // A0
constexpr int kLastNote = 108; // C8


QColor blend(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t,
                            a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

} // namespace

PianoKeyboardWidget::PianoKeyboardWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    setThemeColors(theme::widgetColors(theme::defaultName()));

    m_animTimer.setInterval(30);
    m_breathTimer.setInterval(83); // ~12fps (was 30fps: full piano repaint each tick starved audio)
    connect(&m_breathTimer, &QTimer::timeout, this, [this]{ update(); });
    m_animTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_animTimer, &QTimer::timeout, this, &PianoKeyboardWidget::advanceAnimations);
}

QSize PianoKeyboardWidget::sizeHint() const
{
    return QSize(1100, 160);
}

QSize PianoKeyboardWidget::minimumSizeHint() const
{
    return QSize(600, 110);
}

void PianoKeyboardWidget::setUserNotes(const QSet<int> &notes)
{
    if (m_userNotes == notes)
        return;
    m_userNotes = notes;
    update();
}

void PianoKeyboardWidget::setPlaybackNotes(const QSet<int> &notes)
{
    if (m_playbackNotes == notes)
        return;
    m_playbackNotes = notes;
    if (m_effectsEnabled && m_fadeOut) {
        for (const int note : notes)
            m_playLevels.insert(note, 1.0);
        if (!m_animTimer.isActive())
            m_animTimer.start();
    } else {
        // Instant mode: clear the trail so old keys vanish right away.
        m_playLevels.clear();
    }
    update();
}

void PianoKeyboardWidget::setNoteLabels(const QMap<int, QString> &labels)
{
    m_labels = labels;
    update();
}

void PianoKeyboardWidget::setShowNoteNames(bool show)
{
    if (m_showNoteNames == show)
        return;
    m_showNoteNames = show;
    update();
}

void PianoKeyboardWidget::setHandColors(const QColor &left, const QColor &right)
{
    m_leftColor = left.isValid() ? left : QColor(74, 163, 255);
    m_rightColor = right.isValid() ? right : QColor(232, 184, 75);
    update();
}

void PianoKeyboardWidget::setEffectsEnabled(bool enabled)
{
    if (m_effectsEnabled == enabled)
        return;
    m_effectsEnabled = enabled;
    update();
}

void PianoKeyboardWidget::setOuterGlow(bool enabled)
{
    if (m_outerGlow == enabled)
        return;
    m_outerGlow = enabled;
    update();
}

void PianoKeyboardWidget::setScaleHighlight(const QSet<int> &notes){ m_scaleNotes=notes; update(); }
void PianoKeyboardWidget::setShowFingering(bool on){ m_showFingering=on; update(); }
QStringList PianoKeyboardWidget::breathingThemes()
{
    return {QStringLiteral("Rainbow"), QStringLiteral("Ocean"), QStringLiteral("Sunset"),
            QStringLiteral("Forest"), QStringLiteral("Neon"), QStringLiteral("Aurora")};
}
void PianoKeyboardWidget::setBreathingEnabled(bool on)
{
    m_breathing = on;
    if (on) { m_breathStart = QDateTime::currentMSecsSinceEpoch(); m_breathTimer.start(); }
    else m_breathTimer.stop();
    update();
}
void PianoKeyboardWidget::setBreathingTheme(int theme)
{
    m_breathingTheme = std::clamp(theme, 0, 5);
    m_breathStart = QDateTime::currentMSecsSinceEpoch();
    if (m_breathing) { m_breathTimer.start(); }
    update();
}
void PianoKeyboardWidget::setThemeColors(const theme::WidgetColors &colors)
{
    m_palette.whiteTop = colors.whiteKeyTop;
    m_palette.whiteBottom = colors.whiteKeyBottom;
    m_palette.whiteSide = colors.whiteKeySide;
    m_palette.whiteBorder = colors.whiteKeyBorder;
    m_palette.blackTop = colors.blackKeyTop;
    m_palette.blackBottom = colors.blackKeyBottom;
    m_palette.blackSide = QColor(0, 0, 0);
    m_palette.blackBorder = QColor(0, 0, 0);
    m_palette.user = colors.accent;
    update();
}

void PianoKeyboardWidget::setFadeOut(bool enabled)
{
    if (m_fadeOut == enabled)
        return;
    m_fadeOut = enabled;
    if (!enabled)
        m_playLevels.clear();
    update();
}

QRectF PianoKeyboardWidget::keyRect(int midiNote) const
{
    const double whiteWidth = static_cast<double>(width()) / keys::whiteKeyCount();
    const double blackWidth = whiteWidth * 0.62;
    const double blackHeight = height() * 0.63;

    if (!keys::isBlackKey(midiNote)) {
        const int index = keys::whiteKeyIndex(midiNote);
        if (index < 0)
            return {};
        return QRectF(index * whiteWidth, 0, whiteWidth, height());
    }

    // A black key is centred on the boundary after the preceding white key.
    const int previousWhite = midiNote - 1;
    const int index = keys::whiteKeyIndex(previousWhite);
    if (index < 0)
        return {};
    const double center = (index + 1) * whiteWidth;
    return QRectF(center - blackWidth / 2.0, 0, blackWidth, blackHeight);
}

int PianoKeyboardWidget::noteAt(const QPointF &position) const
{
    // Test black keys first because they overlap white keys.
    for (int note = kFirstNote; note <= kLastNote; ++note) {
        if (!keys::isBlackKey(note))
            continue;
        if (keyRect(note).contains(position))
            return note;
    }
    for (int note = kFirstNote; note <= kLastNote; ++note) {
        if (keys::isBlackKey(note))
            continue;
        if (keyRect(note).contains(position))
            return note;
    }
    return -1;
}

QColor PianoKeyboardWidget::colorFor(int midiNote, bool playback) const
{
    if (!playback)
        return m_palette.user;
    return midiNote < 60 ? m_leftColor : m_rightColor;
}

void PianoKeyboardWidget::setHovered(int midiNote)
{
    if (m_hoverNote == midiNote)
        return;
    m_hoverNote = midiNote;
    m_hoverLevels.insert(midiNote, m_hoverLevels.value(midiNote, 0.0));
    if (!m_animTimer.isActive())
        m_animTimer.start();
    update();
}

void PianoKeyboardWidget::pressNote(int midiNote, const QPointF &position)
{
    if (midiNote < 0) {
        releasePressed();
        return;
    }
    if (midiNote == m_mouseNote)
        return;
    releasePressed();

    m_mouseNote = midiNote;
    m_pressLevels.insert(midiNote, m_pressLevels.value(midiNote, 0.0));
    if (!m_animTimer.isActive())
        m_animTimer.start();

    // Lower on the key means a stronger hit, like a real keyboard.
    const double relative = std::clamp(position.y() / std::max(1, height()), 0.0, 1.0);
    const int velocity = static_cast<int>(55 + relative * 72);
    emit notePressed(midiNote, velocity);
    update();
}

void PianoKeyboardWidget::releasePressed()
{
    if (m_mouseNote < 0)
        return;
    const int note = m_mouseNote;
    m_mouseNote = -1;
    if (!m_animTimer.isActive())
        m_animTimer.start();
    emit noteReleased(note);
    update();
}

void PianoKeyboardWidget::advanceAnimations()
{
    bool moving = false;
    for (auto it = m_hoverLevels.begin(); it != m_hoverLevels.end(); ++it) {
        const qreal target = (it.key() == m_hoverNote) ? 1.0 : 0.0;
        qreal value = it.value();
        value += (target - value) * 0.32;
        if (qAbs(target - value) < 0.01)
            value = target;
        if (!qFuzzyCompare(value + 1.0, it.value() + 1.0))
            moving = true;
        it.value() = value;
    }
    for (auto it = m_pressLevels.begin(); it != m_pressLevels.end(); ++it) {
        const qreal target = (it.key() == m_mouseNote) ? 1.0 : 0.0;
        qreal value = it.value();
        value += (target - value) * 0.42;
        if (qAbs(target - value) < 0.01)
            value = target;
        if (!qFuzzyCompare(value + 1.0, it.value() + 1.0))
            moving = true;
        it.value() = value;
    }
    if (m_effectsEnabled && m_fadeOut) {
        for (auto it = m_playLevels.begin(); it != m_playLevels.end();) {
            const qreal target = m_playbackNotes.contains(it.key()) ? 1.0 : 0.0;
            qreal value = it.value() + (target - it.value()) * 0.22;
            if (qAbs(target - value) < 0.01)
                value = target;
            if (value == 0.0) {
                it = m_playLevels.erase(it);
                moving = true;
            } else {
                it.value() = value;
                if (value != target)
                    moving = true;
                ++it;
            }
        }
    }
    update();
    if (!moving)
        m_animTimer.stop();
}

void PianoKeyboardWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // White keys.
    for (int note = kFirstNote; note <= kLastNote; ++note) {
        if (keys::isBlackKey(note))
            continue;
        const QRectF baseRect = keyRect(note);
        const bool user = m_userNotes.contains(note);
        const qreal playLevel = m_effectsEnabled && m_fadeOut
            ? m_playLevels.value(note, m_playbackNotes.contains(note) ? 1.0 : 0.0)
            : (m_playbackNotes.contains(note) ? 1.0 : 0.0);
        const bool play = playLevel > 0.02;
        const qreal hover = m_effectsEnabled ? m_hoverLevels.value(note, 0.0) : 0.0;
        const qreal press = m_effectsEnabled ? m_pressLevels.value(note, 0.0) : 0.0;

        const double drop = press * 2.4;
        QRectF rect = baseRect;
        rect.translate(0, drop);
        rect.setHeight(std::max(1.0, baseRect.height() - drop));

        // Key side / shadow under the cap.
        QPainterPath sidePath;
        sidePath.addRoundedRect(rect.adjusted(0.5, 0, -0.5, 0), 3, 3);
        painter.fillPath(sidePath, m_palette.whiteSide);

        QRectF cap = rect.adjusted(0.5, 0, -0.5, -3.0);
        QLinearGradient gradient(cap.topLeft(), cap.bottomLeft());
        if (user) {
            gradient.setColorAt(0.0, m_palette.user.lighter(135));
            gradient.setColorAt(1.0, m_palette.user.darker(118));
        } else if (play) {
            const QColor base = colorFor(note, true);
            if (m_fadeOut) {
                // Blend colour -> ivory by the trail level for a soft tail.
                gradient.setColorAt(0.0, blend(m_palette.whiteTop, base.lighter(140), playLevel));
                gradient.setColorAt(1.0, blend(m_palette.whiteBottom, base.darker(118), playLevel));
            } else {
                gradient.setColorAt(0.0, base.lighter(140));
                gradient.setColorAt(1.0, base.darker(118));
            }
        } else {
            gradient.setColorAt(0.0, m_palette.whiteTop);
            gradient.setColorAt(1.0, m_palette.whiteBottom);
        }
        if (hover > 0.0) {
            gradient.setColorAt(0.0, blend(gradient.stops().first().second,
                                           QColor(255, 255, 255), 0.20 * hover));
            gradient.setColorAt(1.0, blend(gradient.stops().last().second,
                                           QColor(255, 255, 255), 0.10 * hover));
        }
        if (press > 0.0) {
            gradient.setColorAt(0.0, gradient.stops().first().second.darker(100 + static_cast<int>(press * 8)));
            gradient.setColorAt(1.0, gradient.stops().last().second.darker(100 + static_cast<int>(press * 5)));
        }

        QPainterPath capPath;
        capPath.addRoundedRect(cap, 3, 3);
        painter.fillPath(capPath, gradient);
        if(!m_scaleNotes.isEmpty() && !m_scaleNotes.contains(note)) painter.fillPath(capPath, QColor(0,0,0,70));
        if (play && m_effectsEnabled && m_outerGlow) {
            QColor glowColor = colorFor(note, true);
            glowColor.setAlpha(static_cast<int>(110 * playLevel));
            QPainterPath glowPath;
            glowPath.addRoundedRect(cap.adjusted(-2.0, -2.0, 2.0, 2.0), 5, 5);
            painter.setPen(QPen(glowColor, 2.4));
            painter.drawPath(glowPath);
        }
        painter.setPen(QPen(blend(m_palette.whiteBorder, QColor(255, 255, 255), 0.3 * hover), 1.0));
        painter.drawPath(capPath);

        // Glossy top edge.
        painter.setPen(QPen(QColor(255, 255, 255, static_cast<int>(70 + 60 * hover)), 1.2));
        painter.drawLine(cap.topLeft() + QPointF(4, 1.5),
                         cap.topRight() + QPointF(-4, 1.5));

        if (m_showNoteNames && note % 12 == 0) {
            painter.setPen(QColor(90, 84, 74, 210));
            QFont font = painter.font();
            font.setPointSizeF(std::max(6.5, cap.width() * 0.30));
            painter.setFont(font);
            painter.drawText(cap.adjusted(0, 0, 0, -4), Qt::AlignHCenter | Qt::AlignBottom,
                             keys::noteName(note));
        }

        if(m_showFingering){
            int pc=(note%12+12)%12;
            static const int fing[12]={1,0,2,0,3,4,0,5,0,1,0,2};
            int f=fing[pc];
            if(f>0 && !keys::isBlackKey(note)){
                painter.setPen(QColor(220,60,60)); QFont ff=painter.font(); ff.setBold(true); painter.setFont(ff);
                painter.drawText(cap.adjusted(0,0,0,-22), Qt::AlignHCenter|Qt::AlignBottom, QString::number(f));
            }
        }
        const auto label = m_labels.constFind(note);
        if (label != m_labels.constEnd() && !label.value().isEmpty()) {
            painter.setPen(user || play ? QColor(30, 24, 10) : QColor(70, 64, 55));
            QFont font = painter.font();
            font.setPointSizeF(std::max(6.0, cap.width() * 0.34));
            font.setBold(true);
            painter.setFont(font);
            painter.drawText(cap.adjusted(0, 0, 0, -14), Qt::AlignHCenter | Qt::AlignBottom,
                             label.value());
        }
    }

    // Black keys.
    for (int note = kFirstNote; note <= kLastNote; ++note) {
        if (!keys::isBlackKey(note))
            continue;
        const QRectF baseRect = keyRect(note);
        const bool user = m_userNotes.contains(note);
        const qreal playLevel = m_effectsEnabled && m_fadeOut
            ? m_playLevels.value(note, m_playbackNotes.contains(note) ? 1.0 : 0.0)
            : (m_playbackNotes.contains(note) ? 1.0 : 0.0);
        const bool play = playLevel > 0.02;
        const qreal hover = m_effectsEnabled ? m_hoverLevels.value(note, 0.0) : 0.0;
        const qreal press = m_effectsEnabled ? m_pressLevels.value(note, 0.0) : 0.0;

        const double drop = press * 2.0;
        QRectF rect = baseRect;
        rect.translate(0, drop);
        rect.setHeight(std::max(1.0, baseRect.height() - drop));

        QPainterPath sidePath;
        sidePath.addRoundedRect(rect.adjusted(1, 2, -1, 0), 3.5, 3.5);
        painter.fillPath(sidePath, m_palette.blackSide);

        QRectF cap = rect.adjusted(0, 0, 0, -2.0);
        QLinearGradient gradient(cap.topLeft(), cap.bottomLeft());
        if (user) {
            gradient.setColorAt(0.0, m_palette.user.lighter(145));
            gradient.setColorAt(1.0, m_palette.user.darker(135));
        } else if (play) {
            const QColor base = colorFor(note, true);
            if (m_fadeOut) {
                gradient.setColorAt(0.0, blend(m_palette.blackTop, base.lighter(150), playLevel));
                gradient.setColorAt(1.0, blend(m_palette.blackBottom, base.darker(135), playLevel));
            } else {
                gradient.setColorAt(0.0, base.lighter(150));
                gradient.setColorAt(1.0, base.darker(135));
            }
        } else {
            gradient.setColorAt(0.0, m_palette.blackTop);
            gradient.setColorAt(1.0, m_palette.blackBottom);
        }
        if (hover > 0.0) {
            gradient.setColorAt(0.0, blend(gradient.stops().first().second,
                                           QColor(255, 255, 255), 0.22 * hover));
            gradient.setColorAt(1.0, blend(gradient.stops().last().second,
                                           QColor(255, 255, 255), 0.10 * hover));
        }
        if (press > 0.0) {
            gradient.setColorAt(0.0, gradient.stops().first().second.darker(100 + static_cast<int>(press * 10)));
            gradient.setColorAt(1.0, gradient.stops().last().second.darker(100 + static_cast<int>(press * 6)));
        }

        QPainterPath capPath;
        capPath.addRoundedRect(cap, 3.5, 3.5);
        painter.fillPath(capPath, gradient);
        if (play && m_effectsEnabled && m_outerGlow) {
            QColor glowColor = colorFor(note, true);
            glowColor.setAlpha(static_cast<int>(130 * playLevel));
            QPainterPath glowPath;
            glowPath.addRoundedRect(cap.adjusted(-2.0, -2.0, 2.0, 2.0), 5.5, 5.5);
            painter.setPen(QPen(glowColor, 2.2));
            painter.drawPath(glowPath);
        }
        painter.setPen(QPen(blend(m_palette.blackBorder, QColor(255, 255, 255), 0.2 * hover), 1.0));
        painter.drawPath(capPath);

        // Subtle top highlight.
        painter.setPen(QPen(QColor(255, 255, 255, static_cast<int>(45 + 60 * hover)), 1.0));
        painter.drawLine(cap.topLeft() + QPointF(3, 2), cap.topRight() + QPointF(-3, 2));

        const auto label = m_labels.constFind(note);
        if (label != m_labels.constEnd() && !label.value().isEmpty()) {
            painter.setPen(user || play ? QColor(25, 20, 8) : QColor(215, 215, 220));
            QFont font = painter.font();
            font.setPointSizeF(std::max(5.5, cap.width() * 0.36));
            font.setBold(true);
            painter.setFont(font);
            painter.drawText(cap.adjusted(0, 0, 0, -5), Qt::AlignHCenter | Qt::AlignBottom,
                             label.value());
        }
    }
    // RGB breathing light overlay (post-keys tint so it actually glows)
    if (m_breathing) {
        double secs = (QDateTime::currentMSecsSinceEpoch() - m_breathStart) / 1000.0;
        double pulse = 0.5 + 0.5 * std::sin(secs * 1.4);
        double reactive = std::clamp(0.35 + (int)m_playbackNotes.size() * 0.06, 0.35, 1.0);
        int baseHue = 0; double hueSpeed = 30.0;
        switch (m_breathingTheme) {
        case 1: baseHue = 200; hueSpeed = 14.0; break;
        case 2: baseHue = 330; hueSpeed = 18.0; break;
        case 3: baseHue = 130; hueSpeed = 12.0; break;
        case 4: baseHue = 280; hueSpeed = 42.0; break;
        case 5: baseHue = 160; hueSpeed = 24.0; break;
        default: baseHue = 0; hueSpeed = 30.0; break;
        }
        int hue = (m_breathingTheme == 1) ? 180 + (int)std::fmod(secs * 14.0, 80.0)
                : (m_breathingTheme == 2) ? (int)std::fmod(300 + secs * 18.0, 360.0)
                : (m_breathingTheme == 3) ? 100 + (int)std::fmod(secs * 12.0, 60.0)
                : (int)std::fmod(baseHue + secs * hueSpeed, 360.0);
        QColor glow = QColor::fromHsl(hue, 85, 58);
        glow.setAlpha(int(48 + 62 * pulse * reactive)); // bumped for visibility on dark keys
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0.0, glow);
        g.setColorAt(0.5, QColor(glow.red(), glow.green(), glow.blue(), int(glow.alpha() * 0.5)));
        g.setColorAt(1.0, QColor(0,0,0,0));
        painter.fillRect(rect(), g);
        double sweep = std::fmod(secs * 0.35, 1.4) - 0.2;
        double bx = sweep * width();
        QLinearGradient stripe(QPointF(bx - 60, 0), QPointF(bx + 60, 0));
        QColor stripeCol = QColor::fromHsl(hue, 90, 65);
        stripeCol.setAlpha(int(55 * reactive));
        stripe.setColorAt(0, QColor(0,0,0,0));
        stripe.setColorAt(0.5, stripeCol);
        stripe.setColorAt(1, QColor(0,0,0,0));
        painter.fillRect(rect(), stripe);

        // Per-key rainbow halo: every key gets its own hue, and sounding keys
        // light up brighter (in sync with the note/echo tail via playLevels).
        for (int note = kFirstNote; note <= kLastNote; ++note) {
            bool sounding = m_playbackNotes.contains(note) || m_userNotes.contains(note);
            qreal level = m_effectsEnabled && m_fadeOut
                ? m_playLevels.value(note, sounding ? 1.0 : 0.0)
                : (sounding ? 1.0 : 0.0);
            if (level < 0.02 && !m_hoverLevels.contains(note)) continue;
            const QRectF r = keyRect(note);
            const int noteHue = int(std::fmod(hue + (note - kFirstNote) * 3.1, 360.0));
            QColor keyGlow = QColor::fromHsl(noteHue, 95, 62);
            keyGlow.setAlpha(int((sounding ? 26 + 95 * level : 18) * reactive));
            QLinearGradient kg(r.topLeft(), r.bottomLeft());
            kg.setColorAt(0.0, keyGlow);
            kg.setColorAt(0.6, QColor(keyGlow.red(), keyGlow.green(), keyGlow.blue(),
                                      int(keyGlow.alpha() * 0.35)));
            kg.setColorAt(1.0, QColor(0, 0, 0, 0));
            painter.fillRect(r.adjusted(1, 0, -1, -2), kg);
        }
    }
}

bool PianoKeyboardWidget::event(QEvent *event){ if(event->type()==QEvent::TouchBegin||event->type()==QEvent::TouchUpdate||event->type()==QEvent::TouchEnd){ auto *touch=static_cast<QTouchEvent*>(event); for(auto pt: touch->points()){ int id=pt.id(); if(event->type()==QEvent::TouchEnd){ auto it=m_pressedPointNotes.find(id); if(it!=m_pressedPointNotes.end()){ emit noteReleased(it.value()); m_pressedPointNotes.remove(id);} } else { int n=noteAt(pt.position()); if(n>=0){ if(!m_pressedPointNotes.contains(id)){ m_pressedPointNotes[id]=n; emit notePressed(n,100);} else if(m_pressedPointNotes[id]!=n){ emit noteReleased(m_pressedPointNotes[id]); m_pressedPointNotes[id]=n; emit notePressed(n,100);} } } } update(); return true; } return QWidget::event(event); }
void PianoKeyboardWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    pressNote(noteAt(event->position()), event->position());
    event->accept();
}

void PianoKeyboardWidget::mouseMoveEvent(QMouseEvent *event)
{
    const int note = noteAt(event->position());
    if (note >= 0) {
        QString text = keys::noteName(note);
        const auto label = m_labels.constFind(note);
        if (label != m_labels.constEnd() && !label.value().isEmpty())
            text += QStringLiteral("   [%1]").arg(label.value());
        text += QStringLiteral("\nClick to play");
        QToolTip::showText(event->globalPosition().toPoint(), text, this);
    } else {
        QToolTip::hideText();
    }

    if (event->buttons() & Qt::LeftButton) {
        if (note != m_mouseNote)
            pressNote(note, event->position());
        event->accept();
        return;
    }
    setHovered(note);
    QWidget::mouseMoveEvent(event);
}

void PianoKeyboardWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    releasePressed();
    event->accept();
}

void PianoKeyboardWidget::leaveEvent(QEvent *event)
{
    setHovered(-1);
    releasePressed();
    QToolTip::hideText();
    QWidget::leaveEvent(event);
}

void PianoKeyboardWidget::contextMenuEvent(QContextMenuEvent *event)
{
    const int note = noteAt(event->pos());
    if (note < 0) {
        event->ignore();
        return;
    }
    emit contextMenuRequested(event->globalPos(), note);
    event->accept();
}
