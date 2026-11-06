// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <QWidget>

namespace theme {
struct WidgetColors;
}

#include <cstdint>
#include <map>
#include <vector>

class KeyboardMapWidget : public QWidget {
    Q_OBJECT
public:
    explicit KeyboardMapWidget(QWidget *parent = nullptr);

    void setActiveScanCodes(const QSet<uint8_t> &codes);
    void setSongMappings(const std::map<uint8_t, std::vector<uint8_t>> &mappings);
    void setUseDefaultLayout(bool useDefault);
    void setShowNoteLabels(bool show);
    void setShowDegrees(bool show);
    void setHandColors(const QColor &left, const QColor &right);
    void setCustomMapping(const QHash<uint8_t, int> &mapping);
    void setThemeColors(const struct theme::WidgetColors &colors);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void notePressed(int midiNote, int velocity, uint8_t scanCode);
    void noteReleased(int midiNote);
    void contextMenuRequested(const QPoint &globalPos, uint8_t scanCode,
                              const std::vector<int> &notes);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    struct Hit {
        uint8_t scanCode = 0;
        std::vector<int> notes;
    };

    Hit hitTest(const QPointF &position) const;
    QString noteLabel(uint8_t scanCode) const;
    void rebuildLabels();
    void pressAt(const QPointF &position);
    void releasePressed();
    void setHovered(uint8_t scanCode);
    void advanceAnimations();

    QSet<uint8_t> m_activeScanCodes;
    std::map<uint8_t, std::vector<uint8_t>> m_mappings;
    QMap<uint8_t, QString> m_labels;
    bool m_useDefaultLayout = true;
    bool m_showNoteLabels = true;
    bool m_showDegrees = false;
    QColor m_leftColor = QColor(74, 163, 255);
    QColor m_rightColor = QColor(232, 184, 75);
    QHash<uint8_t, int> m_customMapping;

    uint8_t m_hoverScanCode = 0;
    uint8_t m_pressedScanCode = 0;
    std::vector<int> m_pressedNotes;
    QHash<uint8_t, qreal> m_hoverLevels;
    QHash<uint8_t, qreal> m_pressLevels;

    struct ThemePalette {
        QColor panelTop, panelBottom, panelBorder;
        QColor keyTop, keyBottom, keyBorder;
        QColor mappedTop, mappedBottom, mappedBorder;
        QColor labelBright, labelDim;
    } m_palette;
    QTimer m_animTimer;
};
