#pragma once
#include <QMainWindow>

class ProcessMonitor;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    // For B and C to connect to processesUpdated.
    ProcessMonitor *processMonitor() const { return monitor_; }

private:
    ProcessMonitor *monitor_ = nullptr;
};
