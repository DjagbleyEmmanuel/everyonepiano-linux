// SPDX-License-Identifier: MIT
#include "mainwindow.h"
#include "version.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QIcon>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QString::fromLatin1(app::kOrganization));
    QCoreApplication::setApplicationName(QString::fromLatin1(app::kName));
    QCoreApplication::setApplicationVersion(QString::fromLatin1(app::kVersion));
    QGuiApplication::setDesktopFileName(QString::fromLatin1(app::kDesktopFile));
    QApplication::setStyle(QStringLiteral("Fusion"));
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, true);

    // The computer keyboard is a piano here: every letter is a note.  A bare
    // Alt press used to arm the menu-bar mnemonics, so Alt then F opened the
    // File menu instead of playing the F key.  The menu entries no longer
    // carry "&" mnemonics (see MainWindow::buildMenus), which removes the
    // accelerators that Alt was triggering.

    application.setWindowIcon(QIcon(QStringLiteral(":/icons/everyonepiano.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Play, learn and export Everyone Piano .eop scores."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(
        QStringLiteral("score"), QStringLiteral("An .eop score to open."));
    parser.process(application);

    MainWindow window;
    window.show();

    const QStringList arguments = parser.positionalArguments();
    if (!arguments.isEmpty()) {
        const QString path = QFileInfo(arguments.first()).absoluteFilePath();
        window.openFile(path);
    } else {
        window.openStartupScore();
    }

    return application.exec();
}
