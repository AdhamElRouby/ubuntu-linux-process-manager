// AlertManager rules: sustain time, fire once, re-arm, removal, app totals; Notifier text.
#include "helpers.h"
#include "alerts/AlertManager.h"
#include "alerts/Notifier.h"

#include <QSignalSpy>
#include <QTest>

using th::fake;

class TestAlerts : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { qRegisterMetaType<AlertRule>("AlertRule"); }
    void cleanup();
    void firesAfterSustainedTicksOnlyOnce();
    void shortSpikeDoesNotFire();
    void rearmsBelowNinetyPercent();
    void ruleRemovedWhenProcessExits();
    void ruleRemovedWhenPidIsReused();
    void appRuleUsesGroupTotals();
    void memoryRule();
    void rulesForTarget();
    void notificationText();

private:
    int addCpuRule(int pid, double threshold);
    void tick(const QVector<ProcessInfo> &snapshot, int times = 1);
    QList<int> ids_;
};

int TestAlerts::addCpuRule(int pid, double threshold) {
    AlertRule rule;
    rule.target = AlertRule::Target::Process;
    rule.pid = pid;
    rule.startTime = quint64(pid) * 100; // matches th::fake()
    rule.displayName = "worker";
    rule.metric = AlertRule::Metric::Cpu;
    rule.threshold = threshold;
    const int id = AlertManager::instance().addRule(rule);
    ids_ << id;
    return id;
}

void TestAlerts::tick(const QVector<ProcessInfo> &snapshot, int times) {
    for (int i = 0; i < times; ++i) {
        AlertManager::instance().onProcessesUpdated(snapshot);
    }
}

void TestAlerts::cleanup() {
    for (int id : ids_) {
        AlertManager::instance().removeRule(id);
    }
    ids_.clear();
}

void TestAlerts::firesAfterSustainedTicksOnlyOnce() {
    addCpuRule(100, 50.0);
    QSignalSpy fired(&AlertManager::instance(), &AlertManager::alertTriggered);
    const QVector<ProcessInfo> hot{fake(100, 1, "worker", "/", "alice", 80.0)};
    tick(hot, AlertManager::kSustainSec - 1);
    QCOMPARE(fired.count(), 0);
    tick(hot);
    QCOMPARE(fired.count(), 1);
    QCOMPARE(fired.first().at(1).toDouble(), 80.0);
    tick(hot, 20);
    QCOMPARE(fired.count(), 1); // one notification per episode
}

void TestAlerts::shortSpikeDoesNotFire() {
    addCpuRule(100, 50.0);
    QSignalSpy fired(&AlertManager::instance(), &AlertManager::alertTriggered);
    const QVector<ProcessInfo> hot{fake(100, 1, "worker", "/", "alice", 80.0)};
    const QVector<ProcessInfo> calm{fake(100, 1, "worker", "/", "alice", 10.0)};
    for (int i = 0; i < 5; ++i) {
        tick(hot, AlertManager::kSustainSec - 1);
        tick(calm);
    }
    QCOMPARE(fired.count(), 0);
}

void TestAlerts::rearmsBelowNinetyPercent() {
    addCpuRule(100, 50.0);
    QSignalSpy fired(&AlertManager::instance(), &AlertManager::alertTriggered);
    tick({fake(100, 1, "worker", "/", "alice", 80.0)}, AlertManager::kSustainSec);
    QCOMPARE(fired.count(), 1);
    tick({fake(100, 1, "worker", "/", "alice", 46.0)}, 3); // below threshold, above 90 %: still fired
    tick({fake(100, 1, "worker", "/", "alice", 80.0)}, AlertManager::kSustainSec);
    QCOMPARE(fired.count(), 1);
    tick({fake(100, 1, "worker", "/", "alice", 44.0)});    // below 45 = 90 %: re-armed
    tick({fake(100, 1, "worker", "/", "alice", 80.0)}, AlertManager::kSustainSec);
    QCOMPARE(fired.count(), 2);
}

void TestAlerts::ruleRemovedWhenProcessExits() {
    const int id = addCpuRule(100, 50.0);
    QSignalSpy removed(&AlertManager::instance(), &AlertManager::ruleRemoved);
    tick({fake(200, 1, "other")});
    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.first().first().toInt(), id);
}

void TestAlerts::ruleRemovedWhenPidIsReused() {
    addCpuRule(100, 50.0);
    QSignalSpy removed(&AlertManager::instance(), &AlertManager::ruleRemoved);
    ProcessInfo reused = fake(100, 1, "worker", "/", "alice", 99.0);
    reused.startTime += 7; // same PID, different process
    tick({reused});
    QCOMPARE(removed.count(), 1);
}

void TestAlerts::appRuleUsesGroupTotals() {
    const QString cg = "/system.slice/build.service";
    AlertRule rule;
    rule.target = AlertRule::Target::App;
    rule.appKey = cg;
    rule.displayName = "build";
    rule.metric = AlertRule::Metric::Cpu;
    rule.threshold = 50.0;
    ids_ << AlertManager::instance().addRule(rule);
    QSignalSpy fired(&AlertManager::instance(), &AlertManager::alertTriggered);
    // Each member is below 50 %, together they are 60 %.
    const QVector<ProcessInfo> snap{fake(300, 1, "make", cg, "root", 30.0), fake(301, 300, "cc1", cg, "root", 30.0)};
    tick(snap, AlertManager::kSustainSec);
    QCOMPARE(fired.count(), 1);
    QCOMPARE(fired.first().at(1).toDouble(), 60.0);
}

void TestAlerts::memoryRule() {
    AlertRule rule;
    rule.pid = 100;
    rule.startTime = 10000;
    rule.metric = AlertRule::Metric::Memory;
    rule.threshold = 512.0 * 1024 * 1024;
    ids_ << AlertManager::instance().addRule(rule);
    QSignalSpy fired(&AlertManager::instance(), &AlertManager::alertTriggered);
    tick({fake(100, 1, "worker", "/", "alice", 0.0, 600LL * 1024 * 1024)}, AlertManager::kSustainSec);
    QCOMPARE(fired.count(), 1);
}

void TestAlerts::rulesForTarget() {
    addCpuRule(100, 50.0);
    addCpuRule(100, 90.0);
    addCpuRule(555, 50.0);
    ProcessTarget t;
    t.displayName = "worker";
    t.processes = {fake(100, 1, "worker")};
    QCOMPARE(AlertManager::instance().rulesFor(t).size(), 2);
}

void TestAlerts::notificationText() {
    AlertRule cpu;
    cpu.metric = AlertRule::Metric::Cpu;
    cpu.threshold = 50.0;
    QCOMPARE(Notifier::describe(cpu, 80.0), QString("CPU 80.0 % > 50.0 % for 5 s"));
    AlertRule mem;
    mem.metric = AlertRule::Metric::Memory;
    mem.threshold = 512.0 * 1024 * 1024;
    QCOMPARE(Notifier::describe(mem, 600.0 * 1024 * 1024), QString("Memory 600 MiB > 512 MiB for 5 s"));
}

QTEST_MAIN(TestAlerts)
#include "test_alerts.moc"
