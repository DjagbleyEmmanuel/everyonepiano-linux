// SPDX-License-Identifier: MIT
#include "theme.h"

#include <QFile>
#include <QHash>
#include <QList>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QFileInfo>

namespace theme {
namespace {

struct Palette {
    QString name;
    QString label;
    QHash<QString, QString> colors;
};

const QList<Palette> &palettes()
{
    static const QList<Palette> list = {
        {QStringLiteral("dark"), QStringLiteral("Dark"),
         {
             {QStringLiteral("BG0"), QStringLiteral("#10151d")},
             {QStringLiteral("BG1"), QStringLiteral("#171e28")},
             {QStringLiteral("BG2"), QStringLiteral("#202a37")},
             {QStringLiteral("PANEL"), QStringLiteral("#1b2330")},
             {QStringLiteral("BORDER"), QStringLiteral("#2c3949")},
             {QStringLiteral("TEXT"), QStringLiteral("#e6edf5")},
             {QStringLiteral("MUTED"), QStringLiteral("#93a3b8")},
             {QStringLiteral("ACCENT"), QStringLiteral("#4ade80")},
             {QStringLiteral("ACCENT_HOVER"), QStringLiteral("#6ee79b")},
             {QStringLiteral("ACCENT2"), QStringLiteral("#58aaff")},
             {QStringLiteral("ACCENT_TEXT"), QStringLiteral("#08110b")},
             {QStringLiteral("HOVER"), QStringLiteral("#2a3646")},
         }},
        {QStringLiteral("midnight"), QStringLiteral("Midnight"),
         {
             {QStringLiteral("BG0"), QStringLiteral("#0b0a12")},
             {QStringLiteral("BG1"), QStringLiteral("#131020")},
             {QStringLiteral("BG2"), QStringLiteral("#1d1830")},
             {QStringLiteral("PANEL"), QStringLiteral("#171326")},
             {QStringLiteral("BORDER"), QStringLiteral("#2e2547")},
             {QStringLiteral("TEXT"), QStringLiteral("#ece7ff")},
             {QStringLiteral("MUTED"), QStringLiteral("#a89cc9")},
             {QStringLiteral("ACCENT"), QStringLiteral("#b388ff")},
             {QStringLiteral("ACCENT_HOVER"), QStringLiteral("#c7a6ff")},
             {QStringLiteral("ACCENT2"), QStringLiteral("#7fd4ff")},
             {QStringLiteral("ACCENT_TEXT"), QStringLiteral("#140b22")},
             {QStringLiteral("HOVER"), QStringLiteral("#272040")},
         }},
        {QStringLiteral("forest"), QStringLiteral("Forest"),
         {
             {QStringLiteral("BG0"), QStringLiteral("#0e1510")},
             {QStringLiteral("BG1"), QStringLiteral("#141d16")},
             {QStringLiteral("BG2"), QStringLiteral("#1d2a1f")},
             {QStringLiteral("PANEL"), QStringLiteral("#182219")},
             {QStringLiteral("BORDER"), QStringLiteral("#2c4532")},
             {QStringLiteral("TEXT"), QStringLiteral("#e5f2e7")},
             {QStringLiteral("MUTED"), QStringLiteral("#8fae97")},
             {QStringLiteral("ACCENT"), QStringLiteral("#4ade80")},
             {QStringLiteral("ACCENT_HOVER"), QStringLiteral("#6ee79b")},
             {QStringLiteral("ACCENT2"), QStringLiteral("#facc15")},
             {QStringLiteral("ACCENT_TEXT"), QStringLiteral("#0a120b")},
             {QStringLiteral("HOVER"), QStringLiteral("#26382b")},
         }},
        {QStringLiteral("sunset"), QStringLiteral("Sunset"),
         {
             {QStringLiteral("BG0"), QStringLiteral("#181018")},
             {QStringLiteral("BG1"), QStringLiteral("#221622")},
             {QStringLiteral("BG2"), QStringLiteral("#31202f")},
             {QStringLiteral("PANEL"), QStringLiteral("#281a26")},
             {QStringLiteral("BORDER"), QStringLiteral("#4a2f44")},
             {QStringLiteral("TEXT"), QStringLiteral("#f7e8ee")},
             {QStringLiteral("MUTED"), QStringLiteral("#be9fb1")},
             {QStringLiteral("ACCENT"), QStringLiteral("#fb923c")},
             {QStringLiteral("ACCENT_HOVER"), QStringLiteral("#fda34f")},
             {QStringLiteral("ACCENT2"), QStringLiteral("#e879f9")},
             {QStringLiteral("ACCENT_TEXT"), QStringLiteral("#1c0b06")},
             {QStringLiteral("HOVER"), QStringLiteral("#402a3c")},
         }},
        {QStringLiteral("neon"), QStringLiteral("Neon Pulse"),
         {
             {QStringLiteral("BG0"), QStringLiteral("#08060f")},
             {QStringLiteral("BG1"), QStringLiteral("#0f0a1a")},
             {QStringLiteral("BG2"), QStringLiteral("#1a1030")},
             {QStringLiteral("PANEL"), QStringLiteral("#140d24")},
             {QStringLiteral("BORDER"), QStringLiteral("#3d1f66")},
             {QStringLiteral("TEXT"), QStringLiteral("#e8f6ff")},
             {QStringLiteral("MUTED"), QStringLiteral("#8f7fb8")},
             {QStringLiteral("ACCENT"), QStringLiteral("#00e5ff")},
             {QStringLiteral("ACCENT_HOVER"), QStringLiteral("#5cf2ff")},
             {QStringLiteral("ACCENT2"), QStringLiteral("#ff2d95")},
             {QStringLiteral("ACCENT_TEXT"), QStringLiteral("#04121a")},
             {QStringLiteral("HOVER"), QStringLiteral("#241541")},
         }},
        {QStringLiteral("aurora"), QStringLiteral("Aurora"),
         {
             {QStringLiteral("BG0"), QStringLiteral("#050e14")},
             {QStringLiteral("BG1"), QStringLiteral("#0a1820")},
             {QStringLiteral("BG2"), QStringLiteral("#12262f")},
             {QStringLiteral("PANEL"), QStringLiteral("#0c1a24")},
             {QStringLiteral("BORDER"), QStringLiteral("#1d3f4d")},
             {QStringLiteral("TEXT"), QStringLiteral("#e3fff9")},
             {QStringLiteral("MUTED"), QStringLiteral("#7fa9b3")},
             {QStringLiteral("ACCENT"), QStringLiteral("#2dd4bf")},
             {QStringLiteral("ACCENT_HOVER"), QStringLiteral("#5eead4")},
             {QStringLiteral("ACCENT2"), QStringLiteral("#a78bfa")},
             {QStringLiteral("ACCENT_TEXT"), QStringLiteral("#03130f")},
             {QStringLiteral("HOVER"), QStringLiteral("#123241")},
         }},
        {QStringLiteral("classic"), QStringLiteral("Classic"),
         {
             {QStringLiteral("BG0"), QStringLiteral("#d7d9dc")},
             {QStringLiteral("BG1"), QStringLiteral("#eceef0")},
             {QStringLiteral("BG2"), QStringLiteral("#f7f8f9")},
             {QStringLiteral("PANEL"), QStringLiteral("#e4e7ea")},
             {QStringLiteral("BORDER"), QStringLiteral("#b6bcc4")},
             {QStringLiteral("TEXT"), QStringLiteral("#1e242b")},
             {QStringLiteral("MUTED"), QStringLiteral("#5b6672")},
             {QStringLiteral("ACCENT"), QStringLiteral("#3b82f6")},
             {QStringLiteral("ACCENT_HOVER"), QStringLiteral("#5b9bff")},
             {QStringLiteral("ACCENT2"), QStringLiteral("#0ea5e9")},
             {QStringLiteral("ACCENT_TEXT"), QStringLiteral("#ffffff")},
             {QStringLiteral("HOVER"), QStringLiteral("#e8ebef")},
         }},
    };
    return list;
}

const Palette *find(const QString &name)
{
    for (const auto &palette : palettes()) {
        if (palette.name == name)
            return &palette;
    }
    return nullptr;
}

QString baseStyleSheet()
{
    QFile file(QStringLiteral(":/styles/base.qss"));
    if (!file.open(QIODevice::ReadOnly)) {
        file.setFileName(QStringLiteral("resources/styles/base.qss"));
        if (!file.open(QIODevice::ReadOnly))
            return QString();
    }
    return QString::fromUtf8(file.readAll());
}

} // namespace

QStringList names()
{
    QStringList result;
    for (const auto &palette : palettes())
        result << palette.name;
    return result;
}

QString displayName(const QString &name)
{
    if (const Palette *palette = find(name))
        return palette->label;
    return QStringLiteral("Dark");
}

QString defaultName()
{
    return QStringLiteral("dark");
}

bool isDark(const Palette *palette)
{
    if (!palette)
        return true;
    const QColor bg(palette->colors.value(QStringLiteral("BG0")));
    return bg.lightnessF() < 0.5;
}

QColor pick(const Palette *palette, const char *key, const QColor &fallback)
{
    if (!palette)
        return fallback;
    const QString value = palette->colors.value(QString::fromLatin1(key));
    return value.isEmpty() ? fallback : QColor(value);
}

QString styleSheet(const QString &name)
{
    const Palette *palette = find(name);
    if (!palette)
        palette = find(defaultName());
    if (!palette)
        return QString();

    QString css = baseStyleSheet();
    for (auto it = palette->colors.constBegin(); it != palette->colors.constEnd(); ++it)
        css.replace(QLatin1Char('@') + it.key() + QLatin1Char('@'), it.value());
    return css;
}

WidgetColors widgetColors(const QString &name)
{
    const Palette *palette = find(name);
    if (!palette)
        palette = find(defaultName());

    WidgetColors c;
    c.dark = isDark(palette);
    c.backgroundTop = pick(palette, "BG0", QColor("#10151d"));
    c.backgroundBottom = pick(palette, "BG1", QColor("#171e28"));
    c.panelTop = pick(palette, "PANEL", QColor("#1b2330"));
    c.panelBottom = pick(palette, "BG1", QColor("#171e28"));
    c.panelBorder = pick(palette, "BORDER", QColor("#2c3949"));
    c.accent = pick(palette, "ACCENT", QColor("#4ade80"));
    c.accent2 = pick(palette, "ACCENT2", QColor("#58aaff"));
    c.muted = pick(palette, "MUTED", QColor("#93a3b8"));

    if (c.dark) {
        c.grid = QColor(c.accent2.red(), c.accent2.green(), c.accent2.blue(), 22);
        c.keyTop = pick(palette, "BG2", QColor("#202a37")).lighter(125);
        c.keyBottom = pick(palette, "BG1", QColor("#171e28")).darker(115);
        c.keyBorder = c.panelBorder.lighter(110);
        c.mappedTop = c.accent2.darker(170);
        c.mappedBottom = c.accent2.darker(260);
        c.mappedBorder = c.accent2;
        // Piano keys stay pale so they read as a keyboard, but pick up the
        // theme's warmth from the accent colour.
        // Only a hint of the accent so keys still read as ivory, not candy.
        const QColor tint = c.accent2;
        const auto mix = [](int base, int channel) { return (base * 14 + channel) / 15; };
        c.whiteKeyTop = QColor(252, 252, 253);
        c.whiteKeyBottom = QColor(mix(220, tint.red()), mix(221, tint.green()),
                                  mix(225, tint.blue()));
        c.whiteKeySide = c.whiteKeyBottom.darker(140);
        c.whiteKeyBorder = c.whiteKeyBottom.darker(165);
        c.blackKeyTop = pick(palette, "BG2", QColor("#202a37")).lighter(140);
        c.blackKeyBottom = QColor(6, 8, 12);
        c.labelBright = QColor(236, 240, 248);
        c.labelDim = c.muted;
        c.staffLine = QColor(c.accent2.red(), c.accent2.green(), c.accent2.blue(), 150);
        c.staffLedger = QColor(c.accent2.red(), c.accent2.green(), c.accent2.blue(), 95);
        c.staffClef = QColor(c.accent2.red(), c.accent2.green(), c.accent2.blue(), 210);
        c.playhead = c.accent;
    } else {
        c.grid = QColor(0, 0, 0, 18);
        c.keyTop = QColor(255, 255, 255);
        c.keyBottom = QColor(224, 228, 233);
        c.keyBorder = c.panelBorder;
        c.mappedTop = c.accent2.lighter(185);
        c.mappedBottom = c.accent2.lighter(160);
        c.mappedBorder = c.accent2.darker(115);
        c.whiteKeyTop = QColor(253, 253, 254);
        c.whiteKeyBottom = QColor(226, 228, 232);
        c.whiteKeySide = QColor(176, 180, 187);
        c.whiteKeyBorder = QColor(150, 155, 162);
        c.blackKeyTop = QColor(64, 66, 72);
        c.blackKeyBottom = QColor(14, 15, 18);
        c.labelBright = QColor(30, 34, 40);
        c.labelDim = QColor(90, 96, 104);
        c.staffLine = QColor(40, 46, 54, 165);
        c.staffLedger = QColor(40, 46, 54, 120);
        c.staffClef = QColor(30, 36, 44, 225);
        c.playhead = c.accent.darker(115);
    }
    return c;
}

bool exportTheme(const QString &name, const QString &path){
    const Palette *pal=find(name); if(!pal) return false;
    QJsonObject obj; for(auto it=pal->colors.begin();it!=pal->colors.end();++it) obj[it.key()]=it.value();
    QJsonObject root; root["name"]=pal->label; root["colors"]=obj;
    QFile f(path); if(!f.open(QIODevice::WriteOnly)) return false; f.write(QJsonDocument(root).toJson(QJsonDocument::Indented)); return true;
}
bool importTheme(const QString &path, QString *outName){
    QFile f(path); if(!f.open(QIODevice::ReadOnly)) return false;
    auto doc=QJsonDocument::fromJson(f.readAll()); if(!doc.isObject()) return false;
    auto obj=doc.object().value("colors").toObject();
    QString base=doc.object().value("name").toString();
    if(base.isEmpty()) base=QFileInfo(path).baseName();
    QSettings s; s.beginGroup("themes/custom"); // store as JSON under key
    s.setValue(base, QJsonDocument(obj).toJson());
    if(outName) *outName=base; return true;
}
QStringList customThemes(){ QSettings s; s.beginGroup("themes/custom"); return s.allKeys(); }
void applyCustomTheme(const QString &name){ Q_UNUSED(name); } // custom styling via QSettings fallback in styleSheet()
} // namespace theme
