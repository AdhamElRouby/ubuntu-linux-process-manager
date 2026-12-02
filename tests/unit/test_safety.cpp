// SafetyPolicy and SignalCatalog: what is blocked, what only warns.
#include "helpers.h"
#include "control/SafetyPolicy.h"
#include "control/SignalCatalog.h"

#include <QTest>

#include <csignal>

using th::fake;

class TestSafety : public QObject {
    Q_OBJECT

private slots:
    void blocked_data();
    void blocked();
    void warnings_data();
    void warnings();
    void ordinaryProcessIsQuiet();
    void signalCatalog();
};

static constexpr int kSelf = 4242;

void TestSafety::blocked_data() {
    QTest::addColumn<int>("pid");
    QTest::addColumn<char>("state");
    QTest::addColumn<QString>("reason");
    QTest::newRow("PID 0") << 0 << 'S' << "invalid PID";
    QTest::newRow("negative PID") << -1 << 'S' << "invalid PID";
    QTest::newRow("PID 1") << 1 << 'S' << "PID 1";
    QTest::newRow("Proctor itself") << kSelf << 'S' << "itself";
    QTest::newRow("zombie") << 500 << 'Z' << "already exited";
    QTest::newRow("dead") << 500 << 'X' << "already exited";
}

void TestSafety::blocked() {
    QFETCH(int, pid);
    QFETCH(char, state);
    QFETCH(QString, reason);
    ProcessInfo p = fake(pid, 1, "victim");
    p.state = state;
    for (const SafetyFinding &f : {SafetyPolicy::inspectForStop(p, kSelf), SafetyPolicy::inspectForForceKill(p, kSelf)}) {
        QVERIFY(f.blocked);
        QVERIFY2(f.reason.contains(reason), qPrintable(f.reason));
    }
}

void TestSafety::warnings_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<char>("state");
    QTest::addColumn<QString>("cgroup");
    QTest::addColumn<QString>("warning");
    QTest::newRow("disk wait") << "dd" << 'D' << "/" << "uninterruptible";
    QTest::newRow("stopped") << "vim" << 'T' << "/" << "already stopped";
    QTest::newRow("traced") << "app" << 't' << "/" << "already stopped";
    QTest::newRow("service") << "nginx" << 'S' << "/system.slice/nginx.service" << "restarted";
    QTest::newRow("sshd") << "sshd" << 'S' << "/" << "remote session";
    QTest::newRow("shell") << "bash" << 'S' << "/" << "shell";
    QTest::newRow("desktop") << "gnome-shell" << 'S' << "/" << "desktop";
}

void TestSafety::warnings() {
    QFETCH(QString, name);
    QFETCH(char, state);
    QFETCH(QString, cgroup);
    QFETCH(QString, warning);
    ProcessInfo p = fake(500, 1, name, cgroup);
    p.state = state;
    const SafetyFinding f = SafetyPolicy::inspectForStop(p, kSelf);
    QVERIFY(!f.blocked);
    QVERIFY2(f.warning.contains(warning, Qt::CaseInsensitive), qPrintable(f.warning));
}

void TestSafety::ordinaryProcessIsQuiet() {
    const ProcessInfo p = fake(500, 1, "sleep", "/user.slice/user-1000.slice/session-2.scope");
    const SafetyFinding stop = SafetyPolicy::inspectForStop(p, kSelf);
    QVERIFY(!stop.blocked);
    QVERIFY(stop.warning.isEmpty());
    const SafetyFinding kill = SafetyPolicy::inspectForForceKill(p, kSelf);
    QVERIFY(!kill.blocked);
    QVERIFY(kill.warning.contains("SIGKILL cannot be caught")); // force kill always explains itself
}

void TestSafety::signalCatalog() {
    QList<int> numbers;
    for (const SignalDefinition &s : supportedSignals()) {
        numbers << s.number;
        QVERIFY(!s.description.isEmpty());
    }
    std::sort(numbers.begin(), numbers.end());
    QList<int> expected{SIGHUP, SIGKILL, SIGTERM, SIGCONT, SIGSTOP};
    std::sort(expected.begin(), expected.end());
    QCOMPARE(numbers, expected);
}

QTEST_MAIN(TestSafety)
#include "test_safety.moc"
