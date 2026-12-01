#pragma once
#include "shared/ProcessInfo.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QVector>

// One row of the "top consumers" lists.
struct ProcessUsage {
    int pid = 0;
    QString name;
    double cpu = 0.0; // % of the whole machine (same number as the Processes tab)
    qint64 mem = 0;   // RSS in bytes
};

// System-wide numbers for one moment. Rates are per second since the previous sample.
struct SystemSnapshot {
    double cpu = 0.0;      // busy % of all CPUs, 0..100
    QVector<double> cores; // busy % per core, 0..100
    qint64 memTotal = 0;   // bytes
    qint64 memUsed = 0;    // MemTotal - MemAvailable
    qint64 swapTotal = 0;
    qint64 swapUsed = 0;
    double load1 = 0.0, load5 = 0.0, load15 = 0.0;
    int processes = 0;
    int threads = 0;
    int running = 0;        // processes in state R
    double diskRead = 0.0;  // bytes/s, whole disks only (no partitions or loop devices)
    double diskWrite = 0.0;
    double netDown = 0.0;   // bytes/s, physical interfaces (no lo, docker0, veth...)
    double netUp = 0.0;
    QVector<ProcessUsage> topCpu; // highest first, up to 5
    QVector<ProcessUsage> topMem;

    double memPercent() const { return memTotal > 0 ? 100.0 * double(memUsed) / double(memTotal) : 0.0; }
    double swapPercent() const { return swapTotal > 0 ? 100.0 * double(swapUsed) / double(swapTotal) : 0.0; }
};

// Reads /proc/stat, meminfo, loadavg, diskstats and net/dev each time a process
// snapshot arrives, so the stats bar, Performance tab and Processes tab all show
// the same moment. Keeps the last minute for the graphs. Fake data without /proc (macOS).
class SystemStats : public QObject {
    Q_OBJECT
public:
    static constexpr int HistorySize = 60; // samples, one per second

    explicit SystemStats(QObject *parent = nullptr);

    const SystemSnapshot &latest() const { return latest_; }
    const QVector<SystemSnapshot> &history() const { return history_; } // oldest first

public slots:
    void update(const QVector<ProcessInfo> &processes);

signals:
    void updated(const SystemSnapshot &snapshot);

private:
    struct Counters {
        QVector<quint64> busy, total; // index 0 = all CPUs, then one per core
        quint64 diskRead = 0, diskWrite = 0; // bytes since boot
        quint64 netDown = 0, netUp = 0;
        qint64 timeMs = 0;
        bool valid = false;
    };

    Counters readCounters() const;
    static void readMemory(SystemSnapshot &s);
    static void readLoad(SystemSnapshot &s);
    void fillFake(SystemSnapshot &s) const;

    bool hasProc_ = true;
    QElapsedTimer clock_;
    Counters prev_;
    SystemSnapshot latest_;
    QVector<SystemSnapshot> history_;
};

QString formatRate(double bytesPerSecond); // "1.2 MB/s"
QString formatGB(qint64 bytes);            // "4.8" (GB, one decimal)
