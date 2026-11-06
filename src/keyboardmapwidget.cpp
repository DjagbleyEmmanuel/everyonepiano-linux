// SPDX-License-Identifier: MIT
#include "keyboardmapwidget.h"
#include "keymap.h"
#include "theme.h"

#include <QFont>
#include <QLinearGradient>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kGap = 3.0;
constexpr double kOuterMargin = 6.0;

const QColor kHoverTint(255, 255, 255);
const QColor kActivePlay(74, 163, 255);

QColor blend(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t,
                            a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

} // namespace

KeyboardMapWidget::KeyboardMapWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMinimumHeight(150);

    setThemeColors(theme::widgetColors(theme::defaultName()));

    m_animTimer.setInterval(30);
    m_animTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_animTimer, &QTimer::timeout, this, &KeyboardMapWidget::advanceAnimations);

    rebuildLabels();
}

QSize KeyboardMapWidget::sizeHint() const
{
    return QSize(1100, 190);
}

QSize KeyboardMapWidget::minimumSizeHint() const
{
    return QSize(700, 130);
}

void KeyboardMapWidget::setActiveScanCodes(const QSet<uint8_t> &codes)
{
    if (m_activeScanCodes == codes)
        return;
    m_activeScanCodes = codes;
    update();
}

void KeyboardMapWidget::setSongMappings(const std::map<uint8_t, std::vector<uint8_t>> &mappings)
{
    m_mappings = mappings;
    m_useDefaultLayout = mappings.empty();
    rebuildLabels();
    update();
}

void KeyboardMapWidget::setUseDefaultLayout(bool useDefault)
{
    if (m_useDefaultLayout == useDefault)
        return;
    m_useDefaultLayout = useDefault;
    rebuildLabels();
    update();
}

void KeyboardMapWidget::setShowNoteLabels(bool show)
{
    if (m_showNoteLabels == show)
        return;
    m_showNoteLabels = show;
    update();
}

void KeyboardMapWidget::setShowDegrees(bool show)
{
    if (m_showDegrees == show)
        return;
    m_showDegrees = show;
    rebuildLabels();
    update();
}

void KeyboardMapWidget::setHandColors(const QColor &left, const QColor &right)
{
    m_leftColor = left.isValid() ? left : QColor(74, 163, 255);
    m_rightColor = right.isValid() ? right : QColor(232, 184, 75);
    update();
}

void KeyboardMapWidget::setThemeColors(const theme::WidgetColors &colors)
{
    m_palette.panelTop = colors.panelTop;
    m_palette.panelBottom = colors.panelBottom;
    m_palette.panelBorder = colors.panelBorder;
    m_palette.keyTop = colors.keyTop;
    m_palette.keyBottom = colors.keyBottom;
    m_palette.keyBorder = colors.keyBorder;
    m_palette.mappedTop = colors.mappedTop;
    m_palette.mappedBottom = colors.mappedBottom;
    m_palette.mappedBorder = colors.mappedBorder;
    m_palette.labelBright = colors.labelBright;
    m_palette.labelDim = colors.labelDim;
    update();
}

void KeyboardMapWidget::setCustomMapping(const QHash<uint8_t, int> &mapping)
{
    if (m_customMapping == mapping)
        return;
    m_customMapping = mapping;
    rebuildLabels();
    update();
}

void KeyboardMapWidget::rebuildLabels()
{
    m_labels.clear();
    const bool useDefault = m_useDefaultLayout || m_mappings.empty();
    if (useDefault) {
        for (const auto &row : keys::keyboardRows()) {
            for (const auto &key : row.keys) {
                const Qt::Key qtKey = keys::qtKeyForScanCode(key.scanCode);
                const int note = keys::noteForQtKey(qtKey, 3);
                if (note >= 0)
                    m_labels.insert(key.scanCode, keys::noteName(note));
            }
        }
        return;
    }

    for (const auto &[scanCode, notes] : m_mappings) {
        if (notes.empty())
            continue;
        QStringList parts;
        for (const uint8_t note : notes)
            parts << (m_showDegrees ? keys::degreeName(note) : keys::noteName(note));
        m_labels.insert(scanCode, parts.join(QLatin1Char('/')));
    }

    if (!m_customMapping.isEmpty()) {
        for (auto it = m_customMapping.constBegin(); it != m_customMapping.constEnd(); ++it)
            m_labels.insert(it.key(),
                            m_showDegrees ? keys::degreeName(it.value())
                                          : keys::noteName(it.value()));
    }
}

QString KeyboardMapWidget::noteLabel(uint8_t scanCode) const
{
    return m_labels.value(scanCode);
}

KeyboardMapWidget::Hit KeyboardMapWidget::hitTest(const QPointF &position) const
{
    const auto &rows = keys::keyboardRows();
    if (rows.empty())
        return {};

    double maxUnits = 0.0;
    for (const auto &row : rows) {
        double units = 0.0;
        for (const auto &key : row.keys)
            units += key.width;
        maxUnits = std::max(maxUnits, units);
    }
    if (maxUnits <= 0.0)
        return {};

    const double available = std::max(1.0, width() - 2.0 * kOuterMargin);
    const double unit = available / maxUnits;
    const double rowHeight = (height() - 2.0 * kOuterMargin) / rows.size();

    for (size_t rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
        const auto &row = rows[rowIndex];
        double rowUnits = 0.0;
        for (const auto &key : row.keys)
            rowUnits += key.width;
        const double rowWidth = rowUnits * unit;
        double x = (width() - rowWidth) / 2.0;
        const double y = kOuterMargin + rowIndex * rowHeight;
        for (const auto &key : row.keys) {
            const double w = key.width * unit;
            const QRectF rect(x + kGap / 2, y + kGap / 2, w - kGap, rowHeight - kGap);
            if (rect.contains(position)) {
                Hit hit;
                hit.scanCode = key.scanCode;

                // Custom gaming mapping wins, then the score's mapping, then
                // the standard layout - every visible key stays playable.
                if (m_customMapping.contains(key.scanCode)) {
                    hit.notes.push_back(m_customMapping.value(key.scanCode));
                } else {
                    const auto it = m_mappings.find(key.scanCode);
                    if (!m_useDefaultLayout && it != m_mappings.end() && !it->second.empty()) {
                        for (const uint8_t note : it->second)
                            hit.notes.push_back(note);
                    } else {
                        const int note = keys::noteForQtKey(
                            keys::qtKeyForScanCode(key.scanCode), 3);
                        if (note >= 0)
                            hit.notes.push_back(note);
                    }
                }
                return hit;
            }
            x += w;
        }
    }
    return {};
}

void KeyboardMapWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const auto &rows = keys::keyboardRows();
    if (rows.empty())
        return;

    double maxUnits = 0.0;
    for (const auto &row : rows) {
        double units = 0.0;
        for (const auto &key : row.keys)
            units += key.width;
        maxUnits = std::max(maxUnits, units);
    }
    if (maxUnits <= 0.0)
        return;

    // A soft recessed panel behind the keys.
    const QRectF panel = rect().adjusted(1, 1, -1, -1);
    QLinearGradient panelGradient(panel.topLeft(), panel.bottomLeft());
    QColor panelA = m_palette.panelTop;
    panelA.setAlpha(235);
    QColor panelB = m_palette.panelBottom;
    panelB.setAlpha(235);
    panelGradient.setColorAt(0.0, panelA);
    panelGradient.setColorAt(1.0, panelB);
    QPainterPath panelPath;
    panelPath.addRoundedRect(panel, 10, 10);
    painter.fillPath(panelPath, panelGradient);
    painter.setPen(QPen(m_palette.panelBorder, 1.0));
    painter.drawPath(panelPath);

    const double available = std::max(1.0, width() - 2.0 * kOuterMargin);
    const double unit = available / maxUnits;
    const double rowHeight = (height() - 2.0 * kOuterMargin) / rows.size();

    QFont baseFont = painter.font();
    baseFont.setPointSizeF(std::max(6.0, rowHeight * 0.19));

    for (size_t rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
        const auto &row = rows[rowIndex];
        double rowUnits = 0.0;
        for (const auto &key : row.keys)
            rowUnits += key.width;
        const double rowWidth = rowUnits * unit;
        double x = (width() - rowWidth) / 2.0;
        const double y = kOuterMargin + rowIndex * rowHeight;

        for (const auto &key : row.keys) {
            const double w = key.width * unit;
            QRectF rect(x + kGap / 2, y + kGap / 2, w - kGap, rowHeight - kGap);
            const bool mapped = m_labels.contains(key.scanCode);
            const bool active = m_activeScanCodes.contains(key.scanCode);
            const bool hasNote = mapped && !m_labels.value(key.scanCode).isEmpty();
            const qreal hover = m_hoverLevels.value(key.scanCode, 0.0);
            const qreal press = m_pressLevels.value(key.scanCode, 0.0);

            // Pressing pushes the cap down and reveals a dark side wall.
            const QRectF shadowRect = rect.translated(0, 2.2);
            QPainterPath shadowPath;
            shadowPath.addRoundedRect(shadowRect, 4.0, 4.0);
            painter.fillPath(shadowPath, QColor(0, 0, 0, 90));

            if (press > 0.0)
                rect.translate(0, press * 1.8);

            int activeNote = -1;
            if (m_customMapping.contains(key.scanCode))
                activeNote = m_customMapping.value(key.scanCode);
            else {
                const auto mappingIt = m_mappings.find(key.scanCode);
                if (mappingIt != m_mappings.end() && !mappingIt->second.empty())
                    activeNote = mappingIt->second.front();
                else
                    activeNote = keys::noteForQtKey(keys::qtKeyForScanCode(key.scanCode), 3);
            }
            const QColor activeColor = activeNote >= 0
                ? (activeNote < 60 ? m_leftColor : m_rightColor)
                : kActivePlay;

            QLinearGradient gradient(rect.topLeft(), rect.bottomLeft());
            if (active) {
                gradient.setColorAt(0.0, activeColor.lighter(150));
                gradient.setColorAt(1.0, activeColor.darker(125));
            } else if (hasNote) {
                gradient.setColorAt(0.0, m_palette.mappedTop);
                gradient.setColorAt(1.0, m_palette.mappedBottom);
            } else {
                gradient.setColorAt(0.0, m_palette.keyTop);
                gradient.setColorAt(1.0, m_palette.keyBottom);
            }

            if (hover > 0.0) {
                QColor top = gradient.stops().isEmpty() ? m_palette.keyTop : gradient.stops().first().second;
                QColor bottom = gradient.stops().isEmpty() ? m_palette.keyBottom : gradient.stops().last().second;
                top = blend(top, kHoverTint, 0.16 * hover);
                bottom = blend(bottom, kHoverTint, 0.06 * hover);
                gradient.setColorAt(0.0, top);
                gradient.setColorAt(1.0, bottom);
            }
            if (press > 0.0) {
                QColor top = gradient.stops().first().second.darker(100 + static_cast<int>(press * 18));
                QColor bottom = gradient.stops().last().second.darker(100 + static_cast<int>(press * 10));
                gradient.setColorAt(0.0, top);
                gradient.setColorAt(1.0, bottom);
            }

            QPainterPath path;
            path.addRoundedRect(rect, 4.0, 4.0);
            painter.fillPath(path, gradient);

            QColor border = hasNote ? m_palette.mappedBorder : m_palette.keyBorder;
            if (hover > 0.0)
                border = blend(border, QColor(255, 255, 255), 0.35 * hover);
            if (active)
                border = activeColor.lighter(150);
            painter.setPen(QPen(border, 1.0));
            painter.drawPath(path);

            // Top highlight for a subtle 3D cap.
            painter.setPen(QPen(QColor(255, 255, 255,
                                       static_cast<int>(26 + 34 * hover)),
                                1.0));
            painter.drawLine(rect.topLeft() + QPointF(5, 1.5),
                             rect.topRight() + QPointF(-5, 1.5));

            // Base key label (small, top-left).
            painter.setFont(baseFont);
            painter.setPen(active ? m_palette.labelBright.darker(150) : m_palette.labelDim);
            const QRectF labelRect = rect.adjusted(4, 2, -2, -2);
            painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignTop,
                             QString::fromLatin1(key.label));

            if (m_showNoteLabels && hasNote) {
                QFont noteFont = baseFont;
                noteFont.setPointSizeF(std::max(7.0, rowHeight * 0.26));
                noteFont.setBold(true);
                painter.setFont(noteFont);
                painter.setPen(active ? m_palette.labelBright.darker(160) : m_palette.labelBright);
                painter.drawText(rect.adjusted(1, 2, -1, -2), Qt::AlignCenter,
                                 m_labels.value(key.scanCode));
            }

            x += w;
        }
    }
}

void KeyboardMapWidget::setHovered(uint8_t scanCode)
{
    if (m_hoverScanCode == scanCode)
        return;
    m_hoverScanCode = scanCode;
    m_hoverLevels.insert(scanCode, m_hoverLevels.value(scanCode, 0.0));
    if (!m_animTimer.isActive())
        m_animTimer.start();
}

void KeyboardMapWidget::pressAt(const QPointF &position)
{
    const Hit hit = hitTest(position);
    if (hit.notes.empty()) {
        releasePressed();
        return;
    }
    if (hit.scanCode == m_pressedScanCode)
        return;

    releasePressed();

    const double relative = std::clamp(position.y() / std::max(1, height()), 0.0, 1.0);
    const int velocity = static_cast<int>(60 + relative * 67);

    m_pressedScanCode = hit.scanCode;
    m_pressedNotes = hit.notes;
    m_pressLevels.insert(hit.scanCode, m_pressLevels.value(hit.scanCode, 0.0));
    if (!m_animTimer.isActive())
        m_animTimer.start();

    for (const int note : m_pressedNotes)
        emit notePressed(note, velocity, m_pressedScanCode);
    update();
}

void KeyboardMapWidget::releasePressed()
{
    if (m_pressedScanCode == 0 && m_pressedNotes.empty())
        return;
    for (const int note : m_pressedNotes)
        emit noteReleased(note);
    m_pressedNotes.clear();
    m_pressedScanCode = 0;
    if (!m_animTimer.isActive())
        m_animTimer.start();
    update();
}

void KeyboardMapWidget::advanceAnimations()
{
    bool moving = false;
    for (auto it = m_hoverLevels.begin(); it != m_hoverLevels.end(); ++it) {
        const qreal target = (it.key() == m_hoverScanCode) ? 1.0 : 0.0;
        qreal value = it.value();
        value += (target - value) * 0.32;
        if (qAbs(target - value) < 0.01)
            value = target;
        if (!qFuzzyCompare(value + 1.0, it.value() + 1.0))
            moving = true;
        it.value() = value;
    }
    for (auto it = m_pressLevels.begin(); it != m_pressLevels.end(); ++it) {
        const qreal target = (it.key() == m_pressedScanCode) ? 1.0 : 0.0;
        qreal value = it.value();
        value += (target - value) * 0.42;
        if (qAbs(target - value) < 0.01)
            value = target;
        if (!qFuzzyCompare(value + 1.0, it.value() + 1.0))
            moving = true;
        it.value() = value;
    }
    update();
    if (!moving)
        m_animTimer.stop();
}

void KeyboardMapWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    pressAt(event->position());
    event->accept();
}

void KeyboardMapWidget::mouseMoveEvent(QMouseEvent *event)
{
    const Hit hover = hitTest(event->position());
    setHovered(hover.scanCode);

    if (!hover.notes.empty()) {
        QStringList parts;
        for (const int note : hover.notes)
            parts << QStringLiteral("%1 (%2)").arg(keys::noteName(note),
                                                   keys::degreeName(note));
        const QString text = QStringLiteral("%1  →  %2\nClick to play")
                                 .arg(keys::scanCodeLabel(hover.scanCode),
                                      parts.join(QStringLiteral(" / ")));
        QToolTip::showText(event->globalPosition().toPoint(), text, this);
    } else {
        QToolTip::hideText();
    }

    if (event->buttons() & Qt::LeftButton) {
        if (hover.scanCode != m_pressedScanCode)
            pressAt(event->position());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void KeyboardMapWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    releasePressed();
    event->accept();
}

void KeyboardMapWidget::leaveEvent(QEvent *event)
{
    setHovered(0);
    releasePressed();
    QToolTip::hideText();
    QWidget::leaveEvent(event);
}

void KeyboardMapWidget::contextMenuEvent(QContextMenuEvent *event)
{
    const Hit hit = hitTest(event->pos());
    if (hit.scanCode == 0) {
        event->ignore();
        return;
    }
    emit contextMenuRequested(event->globalPos(), hit.scanCode, hit.notes);
    event->accept();
}
