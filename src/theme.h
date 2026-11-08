// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QString>
#include <QStringList>

namespace theme {

QStringList names();
QString displayName(const QString &name);
QString defaultName();
QString styleSheet(const QString &name);

// Colours for the custom-painted widgets (piano, key map, waterfall, staff),
// so a theme change recolours everything and not just the Qt-styled chrome.
struct WidgetColors {
    QColor backgroundTop;
    QColor backgroundBottom;
    QColor grid;
    QColor panelTop;
    QColor panelBottom;
    QColor panelBorder;
    QColor keyTop;
    QColor keyBottom;
    QColor keyBorder;
    QColor mappedTop;
    QColor mappedBottom;
    QColor mappedBorder;
    QColor whiteKeyTop;
    QColor whiteKeyBottom;
    QColor whiteKeySide;
    QColor whiteKeyBorder;
    QColor blackKeyTop;
    QColor blackKeyBottom;
    QColor labelBright;
    QColor labelDim;
    QColor staffLine;
    QColor staffLedger;
    QColor staffClef;
    QColor playhead;
    QColor accent;
    QColor accent2;
    QColor muted;
    bool dark;   // true when the palette is a dark theme
};

WidgetColors widgetColors(const QString &name);
bool exportTheme(const QString &name, const QString &path);
bool importTheme(const QString &path, QString *outName=nullptr);
QStringList customThemes();
void applyCustomTheme(const QString &name);

} // namespace theme
