#pragma once
#include "processes/ProcReader.h"
#include "shared/ProcessInfo.h"

#include <QObject>
#include <QTimer>
#include <QVector>

// The only place that reads /proc. Every interval it takes a snapshot
// and broadcasts it; the Processes tab, control windows, etc. listen.
class ProcessMonitor : public QObject {
    Q_OBJECT
public:
    explicit ProcessMonitor(QObject *parent = nullptr);

    void start(int intervalMs = 1000);
    const QVector<ProcessInfo> &latest() const { return latest_; }

signals:
    void processesUpdated(const QVector<ProcessInfo> &processes);

private:
    void tick();

    ProcReader reader_;
    QTimer timer_;
    QVector<ProcessInfo> latest_;
};
