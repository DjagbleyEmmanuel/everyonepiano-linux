// SPDX-License-Identifier: MIT
// Render the Settings dialog pages to PNGs for visual inspection.
#include "settingsdialog.h"
#include "theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFileInfo>
#include <QListWidget>
#include <QTextStream>

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("EveryonePiano"));
    QCoreApplication::setApplicationName(QStringLiteral("EveryonePiano Linux"));
    QApplication::setStyle(QStringLiteral("Fusion"));

    QTextStream out(stdout);
    if (argc < 2) {
        out << "usage: settings_shot <output-prefix.png> [theme]\n";
        return 2;
    }
    const QString prefix = QString::fromLocal8Bit(argv[1]);
    const QString theme = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("dark");
    application.setStyleSheet(theme::styleSheet(theme));

    SettingsDialog::Settings settings;
    SettingsDialog dialog(settings);
    dialog.resize(860, 600);
    dialog.show();
    QApplication::processEvents();

    auto *sections = dialog.findChild<QListWidget *>(QStringLiteral("SettingsSections"));
    const int pages = sections ? sections->count() : 0;
    for (int index = 0; index < pages; ++index) {
        sections->setCurrentRow(index);
        QApplication::processEvents();
        const QString outPath = QStringLiteral("%1_%2.png").arg(prefix).arg(index + 1);
        if (!dialog.grab().save(outPath))
            out << "failed to save " << outPath << "\n";
        else
            out << "saved " << outPath << "\n";
    }
    QCoreApplication::quit();
    return 0;
}
