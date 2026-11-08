// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <QTouchEvent>
#include <QWidget>

namespace theme {
struct WidgetColors;
}

class PianoKeyboardWidget : public QWidget {
    Q_OBJECT
public:
    explicit PianoKeyboardWidget(QWidget *parent = nullptr);

    void setUserNotes(const QSet<int> &notes);
    void setPlaybackNotes(const QSet<int> &notes);
    void setNoteLabels(const QMap<int, QString> &labels);
    void setShowNoteNames(bool show);
    void setScaleHighlight(const QSet<int> &notes);
    void setShowFingering(bool on);
    void setBreathingEnabled(bool on);
    void setBreathingTheme(int theme); // 0 rainbow,1 ocean,2 sunset,3 forest,4 neon,5 aurora
    static QStringList breathingThemes();

    // Keypress effect colours, one per hand.
    void setHandColors(const QColor &left, const QColor &right);
    void setEffectsEnabled(bool enabled);
    void setOuterGlow(bool enabled);
    void setFadeOut(bool enabled);
    // Theme palette for the key surfaces.
    void setThemeColors(const struct theme::WidgetColors &colors);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void notePressed(int midiNote, int velocity);
    void noteReleased(int midiNote);
    void contextMenuRequested(const QPoint &globalPos, int midiNote);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    int noteAt(const QPointF &position) const;
    QRectF keyRect(int midiNote) const;
    QColor colorFor(int midiNote, bool playback) const;
    void setHovered(int midiNote);
    void pressNote(int midiNote, const QPointF &position);
    void releasePressed();
    void advanceAnimations();

    QSet<int> m_userNotes;
    QSet<int> m_playbackNotes;
    QMap<int, QString> m_labels;
    bool m_showNoteNames = true;
    QSet<int> m_scaleNotes;
    bool m_showFingering = false;
    QHash<int,int> m_pressedPointNotes;
    QColor m_leftColor = QColor(74, 163, 255);
    QColor m_rightColor = QColor(232, 184, 75);
    bool m_effectsEnabled = true;
    bool m_outerGlow = true;
    bool m_fadeOut = true;
    QHash<int, qreal> m_playLevels;  // 1 = sounding, 0 = silent (fade trail)
    struct ThemePalette {
        QColor whiteTop, whiteBottom, whiteSide, whiteBorder;
        QColor blackTop, blackBottom, blackSide, blackBorder;
        QColor user;
    } m_palette;

    int m_hoverNote = -1;
    int m_mouseNote = -1;
    QHash<int, qreal> m_hoverLevels;
    QHash<int, qreal> m_pressLevels;
    QTimer m_animTimer;
    bool m_breathing = false;
    int m_breathingTheme = 0;
    qint64 m_breathStart = 0;
    QTimer m_breathTimer;
};
