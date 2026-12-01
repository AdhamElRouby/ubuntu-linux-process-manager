#pragma once
#include "shared/ProcessInfo.h"

#include <QHash>
#include <QPair>
#include <QVector>

// Reads all processes from /proc. Fake data when /proc is missing (macOS).
class ProcReader {
public:
    ProcReader();

    QVector<ProcessInfo> read();

private:
    QVector<ProcessInfo> readFake();
    QString username(uint uid);

    // (pid, startTime) -> CPU ticks at the previous read.
    QHash<QPair<int, quint64>, quint64> prevTicks_;
    quint64 prevTotalTicks_ = 0;
    qint64 pageSize_ = 4096;
    QHash<uint, QString> userCache_;
    QVector<ProcessInfo> fake_;
};
