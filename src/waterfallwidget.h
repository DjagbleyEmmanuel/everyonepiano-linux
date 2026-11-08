// SPDX-License-Identifier: MIT
#pragma once

#include "eop.h"

#include <QColor>
#include <QResizeEvent>
#include <QPixmap>
#include <QWidget>

namespace theme {
struct WidgetColors;
}

#include <vector>

class WaterfallWidget : public QWidget {
    Q_OBJECT
public:
    explicit WaterfallWidget(QWidget *parent = nullptr);

    void setSong(const eop::Song &song);
    void setTranspose(int transpose, int leftOctave, int rightOctave);
    void clearSong();
    void setPosition(double timeMs);
    void setPlaying(bool playing);
    void setWindowSeconds(double seconds);

    void setHandColors(const QColor &left, const QColor &right);
    void setEffectsEnabled(bool enabled);
    void setOuterGlow(bool enabled);
    void setFadeOut(bool enabled);

    // Background picture drawn behind the falling notes.  An empty path (or
    // enabled == false) restores the default gradient.
    void setBackgroundImage(const QString &path, bool stretch, int opacityPercent);
    void setThemeColors(const struct theme::WidgetColors &colors);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct Span {
        double startMs = 0.0;
        double endMs = 0.0;
        int note = 0;
        int velocity = 0;
    };

    std::vector<Span> m_spans;
    class QTimer *m_bgDebounce = nullptr;
    double m_positionMs = 0.0;
    double m_windowSeconds = 4.0;
    bool m_playing = false;
    bool m_hasSong = false;

    QColor m_leftColor = QColor(74, 163, 255);
    QColor m_rightColor = QColor(232, 184, 75);
    bool m_effectsEnabled = true;
    bool m_outerGlow = true;

    QPixmap m_background;
    QPixmap m_cachedBackground;
    QSize m_cachedBackgroundSize;
    bool m_backgroundStretch = true;
    int m_backgroundOpacity = 40;
    bool m_fadeOut = true;
    int m_transpose = 0;
    int m_leftOctave = 0;
    int m_rightOctave = 0;

    struct ThemePalette {
        QColor backgroundTop, backgroundBottom, grid, playhead, text;
    } m_palette;
};
