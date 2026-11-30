#include "MainWindow.h"
#include <QTabWidget>
#include "processes/ProcessMonitor.h"
#include "processes/ProcessesTab.h"
#include "performance/PerformanceTab.h"
#include "activity/ActivityTab.h"

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("LPM - Linux Process Manager");
    resize(1000, 700);

    monitor_ = new ProcessMonitor(this);
    auto *processesTab = new ProcessesTab;
    connect(monitor_, &ProcessMonitor::processesUpdated,
            processesTab, &ProcessesTab::updateProcesses);

    auto *tabs = new QTabWidget(this);
    tabs->addTab(processesTab, "Processes");
    tabs->addTab(new PerformanceTab, "Performance");
    tabs->addTab(new ActivityTab, "Activity");
    setCentralWidget(tabs);

    monitor_->start(1000);
}
