// SPDX-License-Identifier: MIT
#pragma once
#include <QWidget>

class QTimer;
namespace audio { class AudioEngine; }

// Animated light drawn INSIDE the main window as a child widget, hugging the
// frame edges. Because it is part of the window it can never lag behind when
// the window moves, never extends outside it, and never covers another app's
// close buttons. The paint is clipped to a narrow border band, so the app's
// own controls are untouched.
class WindowGlow : public QWidget {
    Q_OBJECT
public:
    enum Mode {
        Off = 0,
        Snake,       // glowing snake running around the frame
        Christmas,   // string of blinking coloured bulbs
        Neon,        // steady neon chase
        Rainbow,     // rotating spectrum band
        Pulse,       // whole-frame pulse
        Breath,      // slow breathing
        Reactive,    // follows the sound (incl. reverb/echo tails)
        Theme        // app accent colour
    };

    WindowGlow(QWidget *host, audio::AudioEngine *engine, QWidget *parent = nullptr);
    ~WindowGlow() override;

    void setMode(Mode mode);
    Mode mode() const { return m_mode; }
    void setIntensity(int percent);
    void setThickness(int pixels);
    void setSpeed(int percent);
    static QStringList modeNames();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void syncGeometry();
    QPointF pointOnFrame(double distance) const;
    double framePerimeter() const;

    QWidget *m_host = nullptr;
    audio::AudioEngine *m_engine = nullptr;
    QTimer *m_timer = nullptr;
    Mode m_mode = Off;
    int m_intensity = 75;
    int m_thickness = 8;
    int m_speed = 60;
    float m_level = 0.0f;
    qint64 m_t0 = 0;
    int m_pad = 14;   // border band width inside the window
    int m_corner = 8;
};
