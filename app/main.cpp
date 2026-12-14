#include <QApplication>
#include <QIcon>
#include <QStringList>

#include <cstdio>

#ifdef PPUC_CONFIG_WEBVIEW
#include <QtWebView/QtWebView>
#endif

#include "Appearance.h"
#include "MainWindow.h"
#include "Translations.h"

int main(int argc, char** argv)
{
#ifdef PPUC_CONFIG_WEBVIEW
    // The blocks editor (BlocklyEditor.h): Qt WebView is set up before the application.
    QtWebView::initialize();
#endif
    QApplication application(argc, argv);
    ppucconfig::app::keepNumbersInTheCLocale();
    QApplication::setOrganizationName(QStringLiteral("PPUC"));
    QApplication::setOrganizationDomain(QStringLiteral("ppuc.org"));
    QApplication::setApplicationName(QStringLiteral("PPUC Config Tool"));
    QApplication::setApplicationVersion(QStringLiteral(PPUC_CONFIG_VERSION));
    QIcon icon;
    for (const char* size : {"64", "256", "512"}) {
        icon.addFile(QStringLiteral(":/icons/configtool-%1.png").arg(QLatin1String(size)));
    }
    QApplication::setWindowIcon(icon);
    ppucconfig::app::installTranslations();
    ppucconfig::app::applyTheme(ppucconfig::app::loadTheme());

    // --version, for the packaging scripts and for support: the packaged app starts and says
    // which it is.
    if (QApplication::arguments().contains(QStringLiteral("--version"))) {
        std::printf("PPUC Config Tool %s\n", PPUC_CONFIG_VERSION);
        return 0;
    }

    ppucconfig::app::MainWindow window;
    // The projects open at the last quit open again; one given on the command line beside them.
    window.setSessionEnabled(true);
    window.restoreSession();
    // A project file, zipped game folder or game folder given on the command line, or opened
    // with the tool from the desktop.
    const QStringList arguments = QApplication::arguments();
    if (arguments.size() > 1) {
        window.openPath(arguments.at(1));
    }
    window.show();
    return QApplication::exec();
}
