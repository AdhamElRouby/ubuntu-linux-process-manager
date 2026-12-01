#include "performance/SystemStats.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRandomGenerator>

#include <algorithm>

namespace {

QByteArray readFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

quint64 delta(quint64 now, quint64 before) {
    return now >= before ? now - before : 0; // counters reset (e.g. device removed)
}

double rate(quint64 now, quint64 before, double seconds) {
    return seconds > 0 ? double(delta(now, before)) / seconds : 0.0;
}

// Partitions (sda1) would count the same bytes twice; loop/ram/dm/md are layers over real disks.
bool isWholeDisk(const QByteArray &name) {
    static const char *const layered[] = {"loop", "ram", "zram", "dm-", "md", "sr", "fd"};
    for (const char *prefix : layered) {
        if (name.startsWith(prefix)) {
            return false;
        }
    }
    return QFileInfo::exists("/sys/block/" + QString::fromLatin1(name));
}

// docker0, veth*, bridges and VPN tunnels live under /sys/devices/virtual/net.
bool isVirtualInterface(const QString &iface) {
    return QFileInfo("/sys/class/net/" + iface).canonicalFilePath().contains("/devices/virtual/");
}

QVector<ProcessUsage> topBy(QVector<ProcessUsage> all, bool byCpu) {
    auto value = [byCpu](const ProcessUsage &u) { return byCpu ? u.cpu : double(u.mem); };
    const double minimum = byCpu ? 0.05 : 0.0;
    all.erase(std::remove_if(all.begin(), all.end(),
                             [&](const ProcessUsage &u) { return value(u) <= minimum; }),
              all.end());
    const int n = qMin(5, int(all.size()));
    std::partial_sort(all.begin(), all.begin() + n, all.end(),
                      [&](const ProcessUsage &a, const ProcessUsage &b) { return value(a) > value(b); });
    all.resize(n);
    return all;
}

} // namespace

SystemStats::SystemStats(QObject *parent) : QObject(parent) {
    hasProc_ = QFileInfo::exists("/proc/stat");
    clock_.start();
}

void SystemStats::update(const QVector<ProcessInfo> &processes) {
    SystemSnapshot s;
    s.processes = int(processes.size());
    QVector<ProcessUsage> usage;
    usage.reserve(processes.size());
    for (const ProcessInfo &p : processes) {
        s.threads += p.threads;
        if (p.state == 'R') {
            ++s.running;
        }
        usage.append({p.pid, p.name, p.cpu, p.mem});
    }
    s.topCpu = topBy(usage, true);
    s.topMem = topBy(usage, false);

    bool keep = true; // the first real sample has no rates yet, so it stays out of the graphs
    if (hasProc_) {
        readMemory(s);
        readLoad(s);
        const Counters now = readCounters();
        keep = prev_.valid && now.valid;
        if (keep) {
            const double seconds = double(now.timeMs - prev_.timeMs) / 1000.0;
            if (now.total.size() == prev_.total.size()) { // same number of online CPUs
                for (int i = 0; i < now.total.size(); ++i) {
                    const quint64 total = delta(now.total[i], prev_.total[i]);
                    const quint64 busy = delta(now.busy[i], prev_.busy[i]);
                    const double percent = total > 0 ? qBound(0.0, 100.0 * double(busy) / double(total), 100.0) : 0.0;
                    if (i == 0) {
                        s.cpu = percent;
                    } else {
                        s.cores.append(percent);
                    }
                }
            }
            s.diskRead = rate(now.diskRead, prev_.diskRead, seconds);
            s.diskWrite = rate(now.diskWrite, prev_.diskWrite, seconds);
            s.netDown = rate(now.netDown, prev_.netDown, seconds);
            s.netUp = rate(now.netUp, prev_.netUp, seconds);
        }
        if (s.cores.isEmpty()) {
            s.cores.fill(0.0, qMax(0, int(now.total.size()) - 1));
        }
        prev_ = now;
    } else {
        fillFake(s);
    }

    latest_ = s;
    if (keep) {
        history_.append(s);
        if (history_.size() > HistorySize) {
            history_.removeFirst();
        }
    }
    emit updated(latest_);
}

SystemStats::Counters SystemStats::readCounters() const {
    Counters c;
    c.timeMs = clock_.elapsed();

    // "cpu  user nice system idle iowait irq softirq steal ..." then "cpu0 ...", "cpu1 ..."
    for (const QByteArray &line : readFile("/proc/stat").split('\n')) {
        if (!line.startsWith("cpu")) {
            break; // the cpu lines come first
        }
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 6) {
            continue;
        }
        quint64 total = 0;
        for (int i = 1; i < f.size() && i <= 8; ++i) {
            total += f[i].toULongLong(); // guest time is already inside user
        }
        const quint64 idle = f[4].toULongLong() + f[5].toULongLong(); // idle + iowait
        c.total.append(total);
        c.busy.append(total > idle ? total - idle : 0);
    }

    // "major minor name reads merged sectorsRead ms writes merged sectorsWritten ..." (sectors = 512 B)
    for (const QByteArray &line : readFile("/proc/diskstats").split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 10 || !isWholeDisk(f[2])) {
            continue;
        }
        c.diskRead += f[5].toULongLong() * 512;
        c.diskWrite += f[9].toULongLong() * 512;
    }

    // "  eth0: rxBytes rxPackets ... (8 rx fields) txBytes ..." after two header lines
    quint64 allDown = 0, allUp = 0, physDown = 0, physUp = 0;
    bool anyPhysical = false;
    const QList<QByteArray> netLines = readFile("/proc/net/dev").split('\n');
    for (int i = 2; i < netLines.size(); ++i) {
        const int colon = netLines[i].indexOf(':');
        if (colon < 0) {
            continue;
        }
        const QString iface = QString::fromLatin1(netLines[i].left(colon).trimmed());
        const QList<QByteArray> f = netLines[i].mid(colon + 1).simplified().split(' ');
        if (iface == "lo" || f.size() < 9) {
            continue;
        }
        const quint64 down = f[0].toULongLong();
        const quint64 up = f[8].toULongLong();
        allDown += down;
        allUp += up;
        if (!isVirtualInterface(iface)) {
            physDown += down;
            physUp += up;
            anyPhysical = true;
        }
    }
    c.netDown = anyPhysical ? physDown : allDown; // VPN-only or unusual setups: count everything but lo
    c.netUp = anyPhysical ? physUp : allUp;

    c.valid = !c.total.isEmpty();
    return c;
}

void SystemStats::readMemory(SystemSnapshot &s) {
    QHash<QByteArray, qint64> kb; // "MemTotal:  16314592 kB"
    for (const QByteArray &line : readFile("/proc/meminfo").split('\n')) {
        const int colon = line.indexOf(':');
        if (colon > 0) {
            kb.insert(line.left(colon), line.mid(colon + 1).simplified().split(' ').value(0).toLongLong());
        }
    }
    const qint64 available = kb.contains("MemAvailable")
                                 ? kb.value("MemAvailable")
                                 : kb.value("MemFree") + kb.value("Buffers") + kb.value("Cached");
    s.memTotal = kb.value("MemTotal") * 1024;
    s.memUsed = qMax<qint64>(0, s.memTotal - available * 1024);
    s.swapTotal = kb.value("SwapTotal") * 1024;
    s.swapUsed = qMax<qint64>(0, s.swapTotal - kb.value("SwapFree") * 1024);
}

void SystemStats::readLoad(SystemSnapshot &s) {
    // "0.52 0.58 0.59 2/1234 56789"
    const QList<QByteArray> f = readFile("/proc/loadavg").simplified().split(' ');
    if (f.size() >= 3) {
        s.load1 = f[0].toDouble();
        s.load5 = f[1].toDouble();
        s.load15 = f[2].toDouble();
    }
}

void SystemStats::fillFake(SystemSnapshot &s) const {
    auto *rng = QRandomGenerator::global();
    const double previous = latest_.cpu > 0 ? latest_.cpu : 25.0;
    s.cpu = qBound(3.0, previous + rng->bounded(16.0) - 8.0, 95.0);
    for (int i = 0; i < 8; ++i) {
        s.cores.append(qBound(0.0, s.cpu + rng->bounded(30.0) - 15.0, 100.0));
    }
    s.memTotal = 16LL << 30;
    s.memUsed = qint64(double(s.memTotal) * (0.30 + rng->bounded(0.02)));
    s.swapTotal = 2LL << 30;
    s.swapUsed = 64LL << 20;
    s.load1 = s.cpu / 100.0 * 8.0;
    s.load5 = 1.1;
    s.load15 = 0.9;
    s.diskRead = rng->bounded(2.0e6);
    s.diskWrite = rng->bounded(6.0e5);
    s.netDown = rng->bounded(3.0e6);
    s.netUp = rng->bounded(2.0e5);
}

QString formatRate(double bytesPerSecond) {
    const double kb = 1024.0, mb = kb * 1024, gb = mb * 1024;
    if (bytesPerSecond >= gb) return QString::number(bytesPerSecond / gb, 'f', 1) + " GB/s";
    if (bytesPerSecond >= mb) return QString::number(bytesPerSecond / mb, 'f', 1) + " MB/s";
    if (bytesPerSecond >= kb) return QString::number(bytesPerSecond / kb, 'f', 0) + " KB/s";
    return QString::number(qRound(bytesPerSecond)) + " B/s";
}

QString formatGB(qint64 bytes) {
    return QString::number(double(bytes) / double(1LL << 30), 'f', 1);
}
