// SystemStats: system-wide numbers must agree with the kernel and stay in range.
#include "helpers.h"
#include "performance/SystemStats.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>

class TestSystemStats : public QObject {
    Q_OBJECT

private slots:
    void coresAndRanges();
    void memoryMatchesMeminfo();
    void loadMatchesLoadavg();
    void busyChildRaisesCpuAndTopList();
    void diskWritesAreSeen();
    void historyKeepsSixtySamples();
    void formatting();
};

static qint64 meminfoKb(const QByteArray &key) {
    QFile f("/proc/meminfo");
    f.open(QIODevice::ReadOnly);
    for (const QByteArray &line : f.readAll().split('\n')) {
        if (line.startsWith(key + ":")) {
            return line.mid(key.size() + 1).simplified().split(' ').value(0).toLongLong();
        }
    }
    return -1;
}

void TestSystemStats::coresAndRanges() {
    SystemStats stats;
    ProcReader reader;
    for (int i = 0; i < 4; ++i) {
        stats.update(reader.read());
        QTest::qWait(250);
    }
    const SystemSnapshot &s = stats.latest();
    QCOMPARE(s.cores.size(), qsizetype(::sysconf(_SC_NPROCESSORS_ONLN)));
    QVERIFY(s.cpu >= 0 && s.cpu <= 100);
    for (double c : s.cores) {
        QVERIFY(c >= 0 && c <= 100);
    }
    QVERIFY(s.processes > 0 && s.threads >= s.processes);
    QVERIFY(s.diskRead >= 0 && s.diskWrite >= 0 && s.netDown >= 0 && s.netUp >= 0);
    QCOMPARE(stats.history().size(), qsizetype(3)); // the first sample has no rates yet
}

void TestSystemStats::memoryMatchesMeminfo() {
    SystemStats stats;
    stats.update({});
    const SystemSnapshot &s = stats.latest();
    QCOMPARE(s.memTotal, meminfoKb("MemTotal") * 1024);
    QCOMPARE(s.swapTotal, meminfoKb("SwapTotal") * 1024);
    const qint64 used = (meminfoKb("MemTotal") - meminfoKb("MemAvailable")) * 1024;
    QVERIFY(qAbs(s.memUsed - used) < 64LL * 1024 * 1024); // memory moves a little between reads
    QVERIFY(s.memPercent() > 0 && s.memPercent() < 100);
}

void TestSystemStats::loadMatchesLoadavg() {
    SystemStats stats;
    stats.update({});
    QFile f("/proc/loadavg");
    f.open(QIODevice::ReadOnly);
    const QList<QByteArray> parts = f.readAll().split(' ');
    QVERIFY(qAbs(stats.latest().load1 - parts[0].toDouble()) < 0.5);
}

void TestSystemStats::busyChildRaisesCpuAndTopList() {
    const pid_t busy = th::spawnShell("while :; do :; done");
    SystemStats stats;
    ProcReader reader;
    stats.update(reader.read());
    QTest::qWait(1000);
    stats.update(reader.read());
    const SystemSnapshot s = stats.latest();
    th::killAndReap(busy);
    QVERIFY(s.cpu > 0.0);
    QVERIFY(!s.topCpu.isEmpty());
    bool listed = false;
    for (const ProcessUsage &u : s.topCpu) {
        listed |= u.pid == busy;
    }
    QVERIFY2(listed, "busy child missing from the top CPU list");
    QCOMPARE(s.running >= 1, true);
}

void TestSystemStats::diskWritesAreSeen() {
    SystemStats stats;
    stats.update({});
    QTemporaryDir dir(QDir::homePath() + "/.proctor-test-XXXXXX"); // on the real disk, not tmpfs
    QFile f(dir.path() + "/blob");
    QVERIFY(f.open(QIODevice::WriteOnly));
    const QByteArray chunk(1024 * 1024, 'z');
    for (int i = 0; i < 64; ++i) {
        f.write(chunk);
    }
    f.flush();
    ::fsync(f.handle());
    f.close();
    QTest::qWait(300);
    stats.update({});
    QVERIFY2(stats.latest().diskWrite > 1024 * 1024,
             qPrintable(QString("write rate %1 B/s").arg(stats.latest().diskWrite)));
}

void TestSystemStats::historyKeepsSixtySamples() {
    SystemStats stats;
    for (int i = 0; i < 75; ++i) {
        stats.update({});
    }
    QCOMPARE(stats.history().size(), qsizetype(SystemStats::HistorySize));
}

void TestSystemStats::formatting() {
    QCOMPARE(formatRate(0), QString("0 B/s"));
    QCOMPARE(formatRate(1536), QString("2 KB/s"));
    QCOMPARE(formatRate(1.5 * 1024 * 1024), QString("1.5 MB/s"));
    QCOMPARE(formatRate(2.0 * 1024 * 1024 * 1024), QString("2.0 GB/s"));
    QCOMPARE(formatGB(qint64(4.8 * 1024 * 1024 * 1024)), QString("4.8"));
}

QTEST_MAIN(TestSystemStats)
#include "test_systemstats.moc"
