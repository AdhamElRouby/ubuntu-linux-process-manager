#pragma once
#include "shared/ProcessInfo.h"

#include <QObject>
#include <QThread>
#include <QVector>

class ProcessScanner;

// Runs a ProcessScanner on a worker thread and re-broadcasts its snapshots
// on the UI thread, so listeners are called on the UI thread as before.
class ProcessMonitor : public QObject {
    Q_OBJECT
public:
    explicit ProcessMonitor(QObject *parent = nullptr);
    ~ProcessMonitor() override;

    void start(int intervalMs = 1000);
    const QVector<ProcessInfo> &latest() const { return latest_; }

signals:
    void processesUpdated(const QVector<ProcessInfo> &processes);

private:
    void onSnapshot(const QVector<ProcessInfo> &processes);

    QThread thread_;
    ProcessScanner *scanner_ = nullptr;
    QVector<ProcessInfo> latest_;
};
