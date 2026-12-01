#include <QApplication>
#include <QStringList>

#include "MainWindow.h"

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("PPUC"));
    QApplication::setOrganizationDomain(QStringLiteral("ppuc.org"));
    QApplication::setApplicationName(QStringLiteral("PPUC Config Tool"));
    QApplication::setApplicationVersion(QStringLiteral(PPUC_CONFIG_VERSION));

    ppucconfig::app::MainWindow window;
    // A project file, zipped game folder or game folder given on the command line, or opened
    // with the tool from the desktop.
    const QStringList arguments = QApplication::arguments();
    if (arguments.size() > 1) {
        window.openPath(arguments.at(1));
    }
    window.show();
    return QApplication::exec();
}
