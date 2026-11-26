#include "MainWindow.h"
#include <QTabWidget>
#include "processes/ProcessesTab.h"
#include "performance/PerformanceTab.h"
#include "activity/ActivityTab.h"

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("LPM - Linux Process Manager");
    resize(1000, 700);

    auto *tabs = new QTabWidget(this);
    tabs->addTab(new ProcessesTab, "Processes");
    tabs->addTab(new PerformanceTab, "Performance");
    tabs->addTab(new ActivityTab, "Activity");
    setCentralWidget(tabs);
}
