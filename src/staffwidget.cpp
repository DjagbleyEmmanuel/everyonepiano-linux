// SPDX-License-Identifier: MIT
#include "staffwidget.h"
#include "keymap.h"
#include "theme.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <map>

namespace {


const char kTrebleClef[] = "\xF0\x9D\x84\x9E"; // U+1D11E
const char kBassClef[] = "\xF0\x9D\x84\xA2";   // U+1D122

// Pitch-class -> letter index within an octave (C=0 ... B=6).
const int kLetterForPitchClass[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};

QFont musicFont(double pixelSize)
{
    QFont font;
    font.setFamilies({QStringLiteral("Noto Music"), QStringLiteral("DejaVu Sans")});
    font.setPixelSize(static_cast<int>(std::lround(pixelSize)));
    return font;
}

} // namespace

StaffWidget::StaffWidget(QWidget *parent)
    : QWidget(parent)
{
    setThemeColors(theme::widgetColors(theme::defaultName()));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMinimumHeight(150);
}

QSize StaffWidget::sizeHint() const
{
    return QSize(520, 210);
}

QSize StaffWidget::minimumSizeHint() const
{
    return QSize(320, 150);
}

int StaffWidget::diatonicIndex(int midiNote)
{
    const int pitchClass = midiNote % 12;
    const int octave = midiNote / 12 - 1;
    return octave * 7 + kLetterForPitchClass[pitchClass];
}

void StaffWidget::setSong(const eop::Song &song)
{
    m_spans.clear();
    m_positionMs = 0.0;
    m_activeNotes.clear();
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
                m_spans.push_back(Span{start, std::max(start + 40.0, event.timeMs),
                                       static_cast<int>(event.note),
                                       static_cast<int>(event.velocity)});
            }
        }
    }
    for (const auto &[key, starts] : open) {
        for (const double start : starts)
            m_spans.push_back(Span{start, start + 220.0, key.second, 80});
    }
    std::sort(m_spans.begin(), m_spans.end(),
              [](const Span &a, const Span &b) { return a.startMs < b.startMs; });
    update();
}

void StaffWidget::setTranspose(int transpose, int leftOctave, int rightOctave)
{
    m_transpose = transpose;
    m_leftOctave = leftOctave;
    m_rightOctave = rightOctave;
    update();
}

void StaffWidget::clearSong()
{
    m_spans.clear();
    m_hasSong = false;
    m_positionMs = 0.0;
    m_activeNotes.clear();
    update();
}

void StaffWidget::setPosition(double timeMs)
{
    if (qFuzzyCompare(m_positionMs, timeMs))
        return;
    m_positionMs = timeMs;
    update();
}

void StaffWidget::setPlaying(bool playing)
{
    m_playing = playing;
    update();
}

void StaffWidget::setWindowSeconds(double seconds)
{
    m_windowSeconds = std::clamp(seconds, 1.5, 10.0);
    update();
}

void StaffWidget::setActiveNotes(const QSet<int> &notes)
{
    if (m_activeNotes == notes)
        return;
    m_activeNotes = notes;
    update();
}

void StaffWidget::setThemeColors(const theme::WidgetColors &colors)
{
    m_palette.panelTop = colors.panelTop;
    m_palette.panelBottom = colors.panelBottom;
    m_palette.staffLine = colors.staffLine;
    m_palette.ledger = colors.staffLedger;
    m_palette.clef = colors.staffClef;
    m_palette.playhead = colors.playhead;
    update();
}

void StaffWidget::setHandColors(const QColor &left, const QColor &right)
{
    m_leftColor = left.isValid() ? left : QColor(88, 170, 255);
    m_rightColor = right.isValid() ? right : QColor(236, 189, 84);
    update();
}

void StaffWidget::drawStaff(QPainter &painter, double topLineY, double lineSpacing,
                            int referenceIndex, bool treble)
{
    const double left = 58.0;
    const double right = width() - 14.0;
    if (right <= left)
        return;

    painter.setPen(QPen(m_palette.staffLine, 1.0));
    for (int line = 0; line < 5; ++line) {
        const double y = topLineY + line * lineSpacing;
        painter.drawLine(QPointF(left, y), QPointF(right, y));
    }

    // Clef glyph.
    painter.save();
    painter.setPen(QPen(m_palette.clef, 1.0));
    painter.setFont(musicFont(lineSpacing * 7.4));
    const QRectF clefRect(6.0, topLineY - lineSpacing * 3.3,
                          46.0, lineSpacing * 8.0);
    painter.drawText(clefRect, Qt::AlignCenter,
                     QString::fromUtf8(treble ? kTrebleClef : kBassClef));
    painter.restore();

    // Small double bar line at the right edge.
    painter.setPen(QPen(m_palette.staffLine, 1.4));
    const double bottom = topLineY + 4 * lineSpacing;
    painter.drawLine(QPointF(right - 2, topLineY), QPointF(right - 2, bottom));
    (void)referenceIndex;
}

void StaffWidget::drawNote(QPainter &painter, const Span &span, double x, double y,
                           double lineSpacing, bool active)
{
    const bool leftHand = span.note < 60;
    QColor base = leftHand ? m_leftColor : m_rightColor;
    if (active)
        base = base.lighter(135);

    const double headRx = lineSpacing * 0.78;
    const double headRy = lineSpacing * 0.56;

    // Duration tail, drawn behind the head.
    if (span.endMs - span.startMs > 60.0) {
        QColor tail = base;
        tail.setAlpha(active ? 170 : 90);
        painter.setPen(QPen(tail, std::max(1.5, lineSpacing * 0.22)));
        const double tailEnd = std::min(x + 42.0, x + (span.endMs - span.startMs) * 0.06);
        painter.drawLine(QPointF(x, y), QPointF(tailEnd, y));
    }

    painter.save();
    painter.translate(x, y);
    painter.rotate(-18.0);
    QPainterPath head;
    head.addEllipse(QPointF(0, 0), headRx, headRy);
    painter.fillPath(head, base);
    if (active) {
        painter.setPen(QPen(base.lighter(190), 1.4));
        painter.drawPath(head);
    }
    painter.restore();

    // Accidental for black keys.
    if (keys::isBlackKey(span.note)) {
        painter.setPen(QPen(base.lighter(115), 1.0));
        painter.setFont(musicFont(lineSpacing * 1.9));
        painter.drawText(QRectF(x - headRx * 3.4, y - lineSpacing * 1.2,
                                headRx * 1.7, lineSpacing * 2.4),
                         Qt::AlignCenter, QStringLiteral("\u266F"));
    }

    // Stem, pointing away from the middle line.
    const bool stemUp = (span.note < 60) ? (span.note < 50) : (span.note < 71);
    const double stemLength = lineSpacing * 3.1;
    painter.setPen(QPen(base, std::max(1.3, lineSpacing * 0.18)));
    if (stemUp)
        painter.drawLine(QPointF(x + headRx * 0.85, y - headRy * 0.3),
                         QPointF(x + headRx * 0.85, y - stemLength));
    else
        painter.drawLine(QPointF(x - headRx * 0.85, y + headRy * 0.3),
                         QPointF(x - headRx * 0.85, y + stemLength));
}

void StaffWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient background(0, 0, 0, height());
    background.setColorAt(0.0, m_palette.panelTop);
    background.setColorAt(1.0, m_palette.panelBottom);
    painter.fillRect(rect(), background);

    painter.setPen(QPen(m_palette.staffLine, 1.0));
    painter.drawLine(0, 0, width(), 0);

    if (!m_hasSong) {
        painter.setPen(m_palette.clef);
        painter.setFont(musicFont(13.0));
        painter.drawText(rect(), Qt::AlignCenter,
                         QStringLiteral("Open a score to see the staff"));
        return;
    }

    const double lineSpacing = std::clamp(height() * 0.038, 5.5, 9.0);
    const double trebleTop = height() * 0.16;
    const double bassTop = height() * 0.58;

    drawStaff(painter, trebleTop, lineSpacing, 30, true);
    drawStaff(painter, bassTop, lineSpacing, 18, false);

    const double left = 58.0;
    const double usable = width() - left - 14.0;
    const double windowMs = m_windowSeconds * 1000.0;
    const double preFraction = 0.22;
    const double startTime = m_positionMs - preFraction * windowMs;
    const double endTime = startTime + windowMs;

    const double trebleBottom = trebleTop + 4 * lineSpacing;
    const double bassBottom = bassTop + 4 * lineSpacing;

    const auto xForTime = [&](double t) {
        return left + (t - startTime) / windowMs * usable;
    };

    for (const auto &span : m_spans) {
        if (span.endMs < startTime || span.startMs > endTime)
            continue;

        const double x = xForTime(span.startMs);
        if (x < left - 20.0 || x > width() + 20.0)
            continue;

        const int visualNote = std::clamp(span.note + m_transpose + (span.note < 60 ? m_leftOctave : m_rightOctave) * 12, 21, 108);
        const bool treble = visualNote >= 60;
        const int index = diatonicIndex(visualNote);
        const int reference = treble ? 30 : 18;
        const double bottomLine = treble ? trebleBottom : bassBottom;
        const double y = bottomLine - (index - reference) * (lineSpacing / 2.0);

        // Ledger lines for notes outside the five-line staff.
        const int lowLine = reference;
        const int highLine = reference + 8;
        if (index < lowLine || index > highLine) {
            painter.setPen(QPen(m_palette.ledger, 1.0));
            const double ledgerHalf = lineSpacing * 1.35;
            if (index < lowLine) {
                for (int lineIndex = lowLine - 2; lineIndex >= index; lineIndex -= 2) {
                    const double ly = bottomLine - (lineIndex - reference) * (lineSpacing / 2.0);
                    painter.drawLine(QPointF(x - ledgerHalf, ly), QPointF(x + ledgerHalf, ly));
                }
            } else {
                for (int lineIndex = highLine + 2; lineIndex <= index; lineIndex += 2) {
                    const double ly = bottomLine - (lineIndex - reference) * (lineSpacing / 2.0);
                    painter.drawLine(QPointF(x - ledgerHalf, ly), QPointF(x + ledgerHalf, ly));
                }
            }
        }

        const bool active = m_playing && m_positionMs >= span.startMs
                            && m_positionMs <= span.endMs;
        Span visual = span;
        visual.note = visualNote;
        drawNote(painter, visual, x, y, lineSpacing, active);
    }

    // Playhead.
    const double playheadX = xForTime(m_positionMs);
    painter.setPen(QPen(m_palette.playhead, 1.6));
    painter.drawLine(QPointF(playheadX, trebleTop - lineSpacing),
                     QPointF(playheadX, bassBottom + lineSpacing));

    QPainterPath marker;
    marker.moveTo(playheadX - 4.5, trebleTop - lineSpacing * 1.4);
    marker.lineTo(playheadX + 4.5, trebleTop - lineSpacing * 1.4);
    marker.lineTo(playheadX, trebleTop - lineSpacing * 0.5);
    marker.closeSubpath();
    painter.fillPath(marker, m_palette.playhead);
}
