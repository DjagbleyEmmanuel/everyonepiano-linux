// SPDX-License-Identifier: MIT
#pragma once

#include "eop.h"

#include <QColor>
#include <QSet>
#include <QWidget>

namespace theme {
struct WidgetColors;
}

#include <vector>

class StaffWidget : public QWidget {
    Q_OBJECT
public:
    explicit StaffWidget(QWidget *parent = nullptr);

    void setSong(const eop::Song &song);
    void setTranspose(int transpose, int leftOctave, int rightOctave);
    void clearSong();
    void setPosition(double timeMs);
    void setPlaying(bool playing);
    void setWindowSeconds(double seconds);
    void setActiveNotes(const QSet<int> &notes);
    void setHandColors(const QColor &left, const QColor &right);
    void setThemeColors(const struct theme::WidgetColors &colors);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct Span {
        double startMs = 0.0;
        double endMs = 0.0;
        int note = 0;
        int velocity = 0;
    };

    void drawStaff(QPainter &painter, double topLineY, double lineSpacing,
                   int referenceIndex, bool treble);
    void drawNote(QPainter &painter, const Span &span, double x, double y,
                  double lineSpacing, bool active);
    static int diatonicIndex(int midiNote);

    std::vector<Span> m_spans;
    QSet<int> m_activeNotes;
    int m_transpose = 0;
    int m_leftOctave = 0;
    int m_rightOctave = 0;
    double m_positionMs = 0.0;
    double m_windowSeconds = 4.0;
    bool m_playing = false;
    bool m_hasSong = false;
    QColor m_leftColor = QColor(88, 170, 255);
    QColor m_rightColor = QColor(236, 189, 84);

    struct ThemePalette {
        QColor panelTop, panelBottom, staffLine, ledger, clef, playhead;
    } m_palette;
};
