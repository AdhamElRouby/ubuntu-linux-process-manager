#pragma once
#include "shared/ProcessInfo.h"

#include <QHash>
#include <QPair>
#include <QVector>

// Reads every process from /proc in one go.
// Keeps the previous read's CPU times so it can compute CPU %.
// On systems without /proc (e.g. macOS) it returns fake data instead.
class ProcReader {
public:
    ProcReader();

    // One snapshot of all processes.
    QVector<ProcessInfo> read();

private:
    QVector<ProcessInfo> readFake();
    QString username(uint uid);

    // (pid, startTime) -> utime + stime of the previous read.
    // startTime is part of the key so a reused PID is not mixed up.
    QHash<QPair<int, quint64>, quint64> prevTicks_;
    quint64 prevTotalTicks_ = 0;
    qint64 pageSize_ = 4096;
    QHash<uint, QString> userCache_;
    QVector<ProcessInfo> fake_;
};
