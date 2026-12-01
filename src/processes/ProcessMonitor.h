#pragma once
#include "processes/ProcReader.h"
#include "shared/ProcessInfo.h"

#include <QObject>
#include <QTimer>
#include <QVector>

// Reads /proc every interval and broadcasts the snapshot.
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
