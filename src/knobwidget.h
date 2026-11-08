// SPDX-License-Identifier: MIT
// A 3D-style knob with hover/press glow, tick markings and a value label.
// Replaces the old spins + chip buttons, which could get stuck selected.
#pragma once
#include <QWidget>

class KnobWidget : public QWidget {
    Q_OBJECT
public:
    explicit KnobWidget(QWidget *parent = nullptr);
    void setRange(int min, int max, int step = 1);
    void setValue(int v);
    int value() const { return m_value; }
    void setSuffix(const QString &suffix);
    void setTitle(const QString &title);
    QSize sizeHint() const override;
signals:
    void valueChanged(int v);
protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
private:
    int m_min = 0, m_max = 100, m_step = 1;
    int m_value = 0;
    QString m_suffix;
    QString m_title;
    bool m_hover = false, m_press = false, m_drag = false;
    int m_dragStartY = 0;
    int m_dragStartVal = 0;
};
