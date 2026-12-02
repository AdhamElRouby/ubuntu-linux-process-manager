#include "processes/ProcessMonitor.h"
#include "processes/ProcessScanner.h"

ProcessMonitor::ProcessMonitor(QObject *parent) : QObject(parent) {
    qRegisterMetaType<QVector<ProcessInfo>>(); // so the snapshot can be queued across threads

    thread_.setObjectName("ProcessScanner"); // thread name shown in debuggers and top -H
    scanner_ = new ProcessScanner;
    scanner_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, scanner_, &QObject::deleteLater);
    // Different threads, so Qt queues the call: onSnapshot runs on the UI thread.
    connect(scanner_, &ProcessScanner::snapshotReady, this, &ProcessMonitor::onSnapshot);
}

ProcessMonitor::~ProcessMonitor() {
    thread_.quit(); // ask the scanner's event loop to stop
    thread_.wait(); // a read in progress finishes first
}

void ProcessMonitor::start(int intervalMs) {
    thread_.start();
    // Run start() on the scanner's thread, so its timer is started there.
    QMetaObject::invokeMethod(scanner_, [s = scanner_, intervalMs] { s->start(intervalMs); });
}

void ProcessMonitor::onSnapshot(const QVector<ProcessInfo> &processes) {
    latest_ = processes;
    emit processesUpdated(latest_);
}
