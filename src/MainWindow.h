#pragma once
#include <QMainWindow>

class ProcessMonitor;
class SystemStats;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    // For B and C to connect to processesUpdated.
    ProcessMonitor *processMonitor() const { return monitor_; }
    // System-wide CPU / memory / disk / network, sampled with each process snapshot.
    SystemStats *systemStats() const { return systemStats_; }

private:
    ProcessMonitor *monitor_ = nullptr;
    SystemStats *systemStats_ = nullptr;
};
