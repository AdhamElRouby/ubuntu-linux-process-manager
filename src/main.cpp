#include <QApplication>
#include "MainWindow.h"
#include "shared/Theme.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Proctor");
    QApplication::setApplicationName("Proctor");
    QApplication::setStyle("Fusion"); // same look on every OS
    Theme::loadFont();
    Theme::loadSaved();
    app.setWindowIcon(Theme::appIcon());
    MainWindow window;
    window.show();
    return app.exec();
}
