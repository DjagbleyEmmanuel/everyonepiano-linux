// SPDX-License-Identifier: MIT
// Development helper: render the main window to a PNG for visual inspection.
#include "mainwindow.h"

#include <QApplication>
#include <QFileInfo>
#include <QTextStream>
#include <QTimer>

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("EveryonePiano"));
    QCoreApplication::setApplicationName(QStringLiteral("EveryonePiano Linux"));
    QApplication::setStyle(QStringLiteral("Fusion"));

    QTextStream out(stdout);
    if (argc < 3) {
        out << "usage: ui_shot <score.eop> <output.png> [theme] [width] [height]\n";
        return 2;
    }

    const QString score = QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath();
    const QString output = QString::fromLocal8Bit(argv[2]);
    const QString theme = argc > 3 ? QString::fromLocal8Bit(argv[3]) : QString();
    const int width = argc > 4 ? QString::fromLocal8Bit(argv[4]).toInt() : 1280;
    const int height = argc > 5 ? QString::fromLocal8Bit(argv[5]).toInt() : 860;

    MainWindow window;
    window.resize(width, height);
    window.show();

    if (!theme.isEmpty())
        window.setTheme(theme);

    const bool loaded = window.openFile(score);
    if (!loaded) {
        out << "failed to open " << score << "\n";
        return 1;
    }

    QTimer::singleShot(700, &application, [&] {
        const QPixmap pixmap = window.grab();
        if (!pixmap.save(output)) {
            out << "failed to save " << output << "\n";
            application.exit(1);
            return;
        }
        out << "saved " << output << " (" << pixmap.width() << "x"
            << pixmap.height() << ")\n";
        application.quit();
    });

    return application.exec();
}
