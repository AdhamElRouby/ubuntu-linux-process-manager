// ProcReader: what Proctor reads from /proc must match the kernel's own files.
#include "helpers.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <pwd.h>

class TestProcReader : public QObject {
    Q_OBJECT

private slots:
    void readsOwnProcess();
    void processCountMatchesProc();
    void cpuOfBusyChild();
    void oddNames_data();
    void oddNames();
    void longCommandLine();
    void zombieState();
    void stoppedState();
    void survivesProcessChurn();
};

static int countProcDirs() {
    int n = 0;
    for (const QString &e : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        e.toInt(&ok);
        n += ok;
    }
    return n;
}

void TestProcReader::readsOwnProcess() {
    ProcessInfo me;
    QVERIFY(th::findProcess(::getpid(), me));
    QCOMPARE(me.ppid, int(::getppid()));
    QCOMPARE(me.name, th::commOf(::getpid()));
    QCOMPARE(me.user, QString::fromLocal8Bit(getpwuid(::getuid())->pw_name));
    QVERIFY(me.threads >= 1);
    QVERIFY(me.startTime > 0);
    QVERIFY(me.mem > 0);
    QVERIFY2(me.state == 'R' || me.state == 'S', qPrintable(QString("state %1").arg(me.state)));
    QVERIFY(me.cmdline.contains("test_procreader"));
    QVERIFY(!me.cgroup.isEmpty());
}

void TestProcReader::processCountMatchesProc() {
    const int before = countProcDirs();
    ProcReader reader;
    const int read = reader.read().size();
    const int after = countProcDirs();
    QVERIFY2(read >= qMin(before, after) - 3 && read <= qMax(before, after) + 3,
             qPrintable(QString("read %1, /proc had %2..%3").arg(read).arg(before).arg(after)));
}

void TestProcReader::cpuOfBusyChild() {
    const pid_t busy = th::spawnShell("while :; do :; done");
    QTest::qWait(200);
    ProcReader reader;
    reader.read();
    QTest::qWait(1000);
    double cpu = -1;
    for (const ProcessInfo &p : reader.read()) {
        if (p.pid == busy) {
            cpu = p.cpu;
        }
    }
    th::killAndReap(busy);
    // CPU % is a share of the whole machine: one busy core = 100 / cores.
    const double oneCore = 100.0 / QThread::idealThreadCount();
    QVERIFY2(cpu > oneCore * 0.6 && cpu < oneCore * 1.2,
             qPrintable(QString("busy child %1 %, one core = %2 %").arg(cpu).arg(oneCore)));
}

void TestProcReader::oddNames_data() {
    QTest::addColumn<QString>("fileName");
    QTest::newRow("spaces") << "a b c";
    QTest::newRow("parentheses") << "x) (y";
    QTest::newRow("only parens") << "((()))";
    QTest::newRow("cyrillic") << QString::fromUtf8("процесс");
    QTest::newRow("longer than 15") << "a-very-long-program-name";
}

// The name is the executable's file name cut to 15 bytes; parsing must survive
// spaces and ')' inside it (stat is "pid (name) state ...").
void TestProcReader::oddNames() {
    QFETCH(QString, fileName);
    QTemporaryDir dir;
    const QString link = dir.path() + "/" + fileName;
    QVERIFY(QFile::link("/bin/sleep", link));
    const pid_t pid = th::spawnExec({link.toLocal8Bit(), "30"});
    const QString expected = QString::fromUtf8(fileName.toUtf8().left(15));
    ProcessInfo p;
    const bool found = th::waitForName(pid, expected, p);
    th::killAndReap(pid);
    QVERIFY2(found, qPrintable("never saw name '" + expected + "'"));
    QCOMPARE(p.name, expected);
    QCOMPARE(p.state == 'S' || p.state == 'R', true);
}

void TestProcReader::longCommandLine() {
    std::vector<QByteArray> argv{"/bin/sh", "-c", "sleep 30", "sh"};
    for (int i = 0; i < 200; ++i) {
        argv.push_back(QByteArray(500, 'a' + i % 26));
    }
    const pid_t pid = th::spawnExec(argv);
    ProcessInfo p;
    const bool found = th::waitForName(pid, "sh", p) || th::findProcess(pid, p);
    QFile raw(QString("/proc/%1/cmdline").arg(pid));
    raw.open(QIODevice::ReadOnly);
    QByteArray expected = raw.readAll();
    th::killAndReap(pid);
    QVERIFY(found);
    expected.replace('\0', ' ');
    QCOMPARE(p.cmdline, QString::fromUtf8(expected).trimmed());
    QVERIFY(p.cmdline.size() > 100000);
}

void TestProcReader::zombieState() {
    const pid_t pid = th::spawnShell("exit 0");
    QVERIFY(th::waitForState(pid, 'Z'));
    ProcessInfo p;
    QVERIFY(th::findProcess(pid, p));
    QCOMPARE(p.state, 'Z');
    th::waitExit(pid, 1000);
}

void TestProcReader::stoppedState() {
    const pid_t pid = th::spawnSleep(30);
    ::kill(pid, SIGSTOP);
    QVERIFY(th::waitForState(pid, 'T'));
    ProcessInfo p;
    QVERIFY(th::findProcess(pid, p));
    QCOMPARE(p.state, 'T');
    ::kill(pid, SIGCONT);
    th::killAndReap(pid);
}

// Processes appear and exit while /proc is being read: no crash, no garbage rows.
void TestProcReader::survivesProcessChurn() {
    const pid_t churn = th::spawnShell("i=0; while [ $i -lt 4000 ]; do /bin/true & i=$((i+1)); done; wait");
    ProcReader reader;
    int scans = 0, rows = 0;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 4000 && th::isRunning(churn)) {
        for (const ProcessInfo &p : reader.read()) {
            QVERIFY(p.pid > 0);
            QVERIFY(!p.name.isEmpty());
            QVERIFY(p.ppid >= 0);
            QVERIFY(p.cpu >= 0.0 && p.cpu <= 100.0001);
            ++rows;
        }
        ++scans;
    }
    th::killAndReap(churn);
    QVERIFY(scans > 5);
    qInfo("churn: %d scans, %d rows checked", scans, rows);
}

QTEST_MAIN(TestProcReader)
#include "test_procreader.moc"
