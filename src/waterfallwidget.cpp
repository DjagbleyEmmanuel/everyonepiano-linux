// SPDX-License-Identifier: MIT
#include "waterfallwidget.h"
#include "keymap.h"
#include "theme.h"

#include <QLinearGradient>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <map>

namespace {


double keyCenter(int note, double whiteWidth)
{
    if (!keys::isBlackKey(note)) {
        const int index = keys::whiteKeyIndex(note);
        if (index < 0)
            return -1.0;
        return (index + 0.5) * whiteWidth;
    }
    const int index = keys::whiteKeyIndex(note - 1);
    if (index < 0)
        return -1.0;
    return (index + 1.0) * whiteWidth;
}

} // namespace

WaterfallWidget::WaterfallWidget(QWidget *parent)
    : QWidget(parent)
{
    setThemeColors(theme::widgetColors(theme::defaultName()));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
}

QSize WaterfallWidget::sizeHint() const
{
    return QSize(1100, 150);
}

QSize WaterfallWidget::minimumSizeHint() const
{
    return QSize(600, 90);
}

void WaterfallWidget::setSong(const eop::Song &song)
{
    m_spans.clear();
    m_positionMs = 0.0;
    m_hasSong = song.ok();

    std::map<std::pair<int, int>, std::vector<double>> open;
    for (const auto &event : song.events) {
        const auto key = std::make_pair(static_cast<int>(event.channel),
                                        static_cast<int>(event.note));
        if (event.isNoteOn()) {
            open[key].push_back(event.timeMs);
        } else {
            auto it = open.find(key);
            if (it != open.end() && !it->second.empty()) {
                const double start = it->second.back();
                it->second.pop_back();
                m_spans.push_back(Span{start, std::max(start + 30.0, event.timeMs),
                                       static_cast<int>(event.note),
                                       static_cast<int>(event.velocity)});
            }
        }
    }
    // Close any unterminated notes so they still appear.
    for (const auto &[key, starts] : open) {
        for (const double start : starts)
            m_spans.push_back(Span{start, start + 250.0, key.second, 80});
    }
    std::sort(m_spans.begin(), m_spans.end(),
              [](const Span &a, const Span &b) { return a.startMs < b.startMs; });
    update();
}

void WaterfallWidget::setTranspose(int transpose, int leftOctave, int rightOctave)
{
    m_transpose = transpose;
    m_leftOctave = leftOctave;
    m_rightOctave = rightOctave;
    update();
}

void WaterfallWidget::clearSong()
{
    m_spans.clear();
    m_hasSong = false;
    m_positionMs = 0.0;
    update();
}

void WaterfallWidget::setPosition(double timeMs)
{
    if (qFuzzyCompare(m_positionMs, timeMs))
        return;
    m_positionMs = timeMs;
    update();
}

void WaterfallWidget::setPlaying(bool playing)
{
    m_playing = playing;
    update();
}

void WaterfallWidget::setWindowSeconds(double seconds)
{
    m_windowSeconds = std::clamp(seconds, 1.0, 12.0);
    update();
}

void WaterfallWidget::setHandColors(const QColor &left, const QColor &right)
{
    m_leftColor = left.isValid() ? left : QColor(74, 163, 255);
    m_rightColor = right.isValid() ? right : QColor(232, 184, 75);
    update();
}

void WaterfallWidget::setEffectsEnabled(bool enabled)
{
    if (m_effectsEnabled == enabled)
        return;
    m_effectsEnabled = enabled;
    update();
}

void WaterfallWidget::setOuterGlow(bool enabled)
{
    if (m_outerGlow == enabled)
        return;
    m_outerGlow = enabled;
    update();
}

void WaterfallWidget::setFadeOut(bool enabled)
{
    if (m_fadeOut == enabled)
        return;
    m_fadeOut = enabled;
    update();
}

void WaterfallWidget::setThemeColors(const theme::WidgetColors &colors)
{
    m_palette.backgroundTop = colors.backgroundTop;
    m_palette.backgroundBottom = colors.backgroundBottom;
    m_palette.grid = colors.grid;
    m_palette.playhead = colors.playhead;
    m_palette.text = colors.muted;
    update();
}

void WaterfallWidget::setBackgroundImage(const QString &path, bool stretch,
                                         int opacityPercent)
{
    m_backgroundStretch = stretch;
    m_backgroundOpacity = std::clamp(opacityPercent, 0, 100);
    m_background = path.isEmpty() ? QPixmap() : QPixmap(path);
    m_cachedBackground = QPixmap();
    m_cachedBackgroundSize = QSize();
    update();
}

void WaterfallWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    // Do NOT rescale the background on every resize tick (SmoothTransformation
    // of a large wallpaper is the single heaviest thing in this paint path and
    // was starving the GUI thread during window drags, which in turn starved
    // the audio pump -> scratches). Keep the old cached copy during the drag
    // and rescale once, 150 ms after the last resize.
    if (!m_bgDebounce) {
        m_bgDebounce = new QTimer(this);
        m_bgDebounce->setSingleShot(true);
        connect(m_bgDebounce, &QTimer::timeout, this, [this] { m_cachedBackgroundSize = QSize(); update(); });
    }
    m_bgDebounce->start(150);
    update();
}

void WaterfallWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient background(0, 0, 0, height());
    background.setColorAt(0.0, m_palette.backgroundTop);
    background.setColorAt(1.0, m_palette.backgroundBottom);
    painter.fillRect(rect(), background);

    if (!m_background.isNull() && m_backgroundOpacity > 0) {
        // Cache the size-adjusted image - re-scaling every frame is the
        // single most expensive thing in this paint routine.
        if (m_cachedBackground.isNull() || m_cachedBackgroundSize != size()) {
            m_cachedBackgroundSize = size();
            if (m_backgroundStretch) {
                m_cachedBackground = m_background.scaled(
                    size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            } else {
                const QSize scaled = m_background.size().scaled(
                    size(), Qt::KeepAspectRatioByExpanding);
                const QPixmap cropped = m_background.scaled(
                    scaled, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                const QRect source((cropped.width() - width()) / 2,
                                   (cropped.height() - height()) / 2,
                                   width(), height());
                m_cachedBackground = cropped.copy(source);
            }
        }
        painter.save();
        painter.setOpacity(m_backgroundOpacity / 100.0);
        painter.drawPixmap(rect(), m_cachedBackground);
        painter.restore();
    }

    const double whiteWidth = static_cast<double>(width()) / keys::whiteKeyCount();
    const double windowMs = m_windowSeconds * 1000.0;

    // Vertical key guides.
    painter.setPen(QPen(m_palette.grid, 1.0));
    for (int note = 21; note <= 108; ++note) {
        if (keys::isBlackKey(note))
            continue;
        const double x = keyCenter(note, whiteWidth);
        if (x >= 0.0)
            painter.drawLine(QPointF(x, 0), QPointF(x, height()));
    }

    // Horizontal time guides, one per second.
    for (double t = std::floor(m_positionMs / 1000.0) * 1000.0;
         t <= m_positionMs + windowMs; t += 1000.0) {
        const double y = height() - (t - m_positionMs) / windowMs * height();
        if (y < 0 || y > height())
            continue;
        painter.setPen(QPen(m_palette.grid, 1.0, Qt::DashLine));
        painter.drawLine(QPointF(0, y), QPointF(width(), y));
    }

    if (!m_hasSong) {
        QColor emptyText = m_palette.text;
        emptyText.setAlpha(170);
        painter.setPen(emptyText);
        QFont font = painter.font();
        font.setPointSizeF(12.0);
        painter.setFont(font);
        painter.drawText(rect(), Qt::AlignCenter,
                         QStringLiteral("Open a .eop score to see the falling notes"));
        return;
    }

    // Notes that intersect the visible time window.
    for (const auto &span : m_spans) {
        if (span.endMs < m_positionMs || span.startMs > m_positionMs + windowMs)
            continue;
        const int visualNote = std::clamp(span.note + m_transpose + (span.note < 60 ? m_leftOctave : m_rightOctave) * 12, 21, 108);
        const double x = keyCenter(visualNote, whiteWidth);
        if (x < 0.0)
            continue;
        const bool black = keys::isBlackKey(visualNote);
        const double noteWidth = whiteWidth * (black ? 0.60 : 0.86);
        const double yTop = height() - (span.startMs - m_positionMs) / windowMs * height();
        const double yBottom = height() - (span.endMs - m_positionMs) / windowMs * height();
        QRectF noteRect(x - noteWidth / 2.0, yTop, noteWidth,
                        std::max(3.0, yBottom - yTop));

        // Clip against the widget, but keep a small fade at the edges.
        if (noteRect.bottom() < 0 || noteRect.top() > height())
            continue;
        const QRectF clipped = noteRect.intersected(QRectF(0, 0, width(), height()));
        if (clipped.height() < 1.0)
            continue;

        const QColor base = visualNote < 60 ? m_leftColor : m_rightColor;
        QLinearGradient gradient(clipped.topLeft(), clipped.bottomLeft());
        if (m_fadeOut) {
            const int alpha = std::clamp(120 + span.velocity, 140, 255);
            QColor top = base;
            top.setAlpha(alpha);
            QColor bottom = base.lighter(120);
            bottom.setAlpha(std::min(255, alpha + 25));
            gradient.setColorAt(0.0, top);
            gradient.setColorAt(1.0, bottom);
        } else {
            gradient.setColorAt(0.0, base);
            gradient.setColorAt(1.0, base);
        }

        QPainterPath path;
        path.addRoundedRect(clipped, std::min(5.0, noteWidth / 3.0), std::min(5.0, noteWidth / 3.0));
        if (m_effectsEnabled && m_outerGlow) {
            QColor glowColor = base;
            glowColor.setAlpha(70);
            painter.setPen(QPen(glowColor, 3.0));
            painter.drawPath(path);
        }
        painter.fillPath(path, gradient);
        painter.setPen(QPen(base.lighter(150), 1.0));
        painter.drawPath(path);
    }

    // Playhead glow at the keyboard edge.
    QLinearGradient playhead(0, height() - 8, 0, height());
    QColor glow = m_palette.playhead;
    glow.setAlpha(m_playing ? 200 : 90);
    playhead.setColorAt(0.0, QColor(glow.red(), glow.green(), glow.blue(), 0));
    playhead.setColorAt(1.0, glow);
    painter.fillRect(QRectF(0, height() - 8, width(), 8), playhead);
}
