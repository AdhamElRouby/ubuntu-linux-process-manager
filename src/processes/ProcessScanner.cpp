#include "processes/ProcessScanner.h"

void ProcessScanner::start(int intervalMs) {
    connect(&timer_, &QTimer::timeout, this, &ProcessScanner::tick);
    timer_.start(intervalMs);
    tick(); // show data right away instead of after the first interval
}

void ProcessScanner::tick() {
    emit snapshotReady(reader_.read());
}
