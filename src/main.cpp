#include <QApplication>
#include <QIcon>
#include "MainWindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setStyle("Fusion"); // same look on every OS
    app.setWindowIcon(QIcon(":/lpm-logo.png"));
    MainWindow window;
    window.show();
    return app.exec();
}
