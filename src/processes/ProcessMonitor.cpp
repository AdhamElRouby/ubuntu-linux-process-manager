#include "processes/ProcessMonitor.h"

ProcessMonitor::ProcessMonitor(QObject *parent) : QObject(parent) {
    connect(&timer_, &QTimer::timeout, this, &ProcessMonitor::tick);
}

void ProcessMonitor::start(int intervalMs) {
    timer_.start(intervalMs);
    tick(); // show data right away instead of after the first interval
}

void ProcessMonitor::tick() {
    latest_ = reader_.read();
    emit processesUpdated(latest_);
}
