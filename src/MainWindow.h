#pragma once
#include <QMainWindow>

class ProcessMonitor;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    // Live process snapshots (signal processesUpdated) for B and C to connect to.
    ProcessMonitor *processMonitor() const { return monitor_; }

private:
    ProcessMonitor *monitor_ = nullptr;
};
