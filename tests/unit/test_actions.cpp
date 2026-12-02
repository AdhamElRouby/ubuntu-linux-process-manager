// ProcessActions and ActionController on real child processes.
#include "helpers.h"
#include "control/ActionController.h"
#include "control/ProcessActions.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cerrno>
#include <memory>
#include <sys/resource.h>

class TestActions : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void termEndsProcess();
    void staleStartTimeIsRefused();
    void wrongNameIsRefused();
    void pid1AndSelfAreRefused();
    void unsupportedSignalIsRefused();
    void missingProcessIsRefused();
    void otherUsersProcessIsDenied();
    void pauseAndResume();
    void niceUpAllowedDownDenied();
    void niceRangeChecked();
    void nameCutMidCharacterStillMatches();
    void heldHandleNeverHitsNewProcess();
    void forcedPidReuseIsRefused();
    void stopExitsWithinTimeout();
    void stopEscalatesToKill();
    void stopEscalationDeclined();
    void stopGroupSkipsBlockedMembers();
    void controllerRejectsBadOrBusyStarts();

private:
    std::unique_ptr<th::TempHome> home_;
};

static ProcessTarget single(const ProcessInfo &p) {
    ProcessTarget t;
    t.displayName = p.name;
    t.processes = {p};
    t.kind = ProcessTarget::Kind::SingleProcess;
    return t;
}

// Starts `sleep` and returns its verified snapshot.
static pid_t startSleep(ProcessInfo &p, int seconds = 60) {
    const pid_t pid = th::spawnSleep(seconds);
    if (!th::waitForName(pid, "sleep", p)) {
        th::killAndReap(pid);
        return -1;
    }
    return pid;
}

// Makes the next fork() get `want` (root only; /proc/sys/kernel/ns_last_pid).
static bool setNextPid(pid_t want) {
    QFile f("/proc/sys/kernel/ns_last_pid");
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    return f.write(QByteArray::number(want - 1)) > 0;
}

static pid_t forceSleepWithPid(pid_t want) {
    for (int attempt = 0; attempt < 50; ++attempt) {
        if (!setNextPid(want)) {
            return -1;
        }
        const pid_t pid = th::spawnSleep(60);
        if (pid == want) {
            return pid;
        }
        th::killAndReap(pid);
    }
    return -1;
}

void TestActions::initTestCase() {
    home_ = std::make_unique<th::TempHome>();
}

void TestActions::termEndsProcess() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    QVERIFY(pid > 0);
    const ActionResult r = ProcessActions::sendSignal(p, SIGTERM);
    QVERIFY2(r.success, qPrintable(r.message));
    int status = 0;
    QVERIFY(th::waitExit(pid, 2000, &status));
    QVERIFY(WIFSIGNALED(status));
    QCOMPARE(WTERMSIG(status), SIGTERM);
}

void TestActions::staleStartTimeIsRefused() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    p.startTime += 1; // what a reused PID looks like
    const ActionResult r = ProcessActions::sendSignal(p, SIGKILL);
    const bool running = th::isRunning(pid);
    th::killAndReap(pid);
    QVERIFY(!r.success);
    QCOMPARE(r.errorNumber, 0);
    QVERIFY2(r.message.contains("no longer matches"), qPrintable(r.message));
    QVERIFY(running);
}

void TestActions::wrongNameIsRefused() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    p.name = "not-sleep";
    const ActionResult r = ProcessActions::sendSignal(p, SIGKILL);
    const bool running = th::isRunning(pid);
    th::killAndReap(pid);
    QVERIFY(!r.success);
    QVERIFY(running);
}

void TestActions::pid1AndSelfAreRefused() {
    ProcessInfo init;
    QVERIFY(th::findProcess(1, init));
    QVERIFY(!ProcessActions::sendSignal(init, SIGTERM).success);
    QVERIFY(!ProcessActions::changeNice(init, 5).success);

    ProcessInfo me;
    QVERIFY(th::findProcess(::getpid(), me));
    const ActionResult r = ProcessActions::sendSignal(me, SIGCONT);
    QVERIFY(!r.success);
    QVERIFY2(r.message.contains("blocked"), qPrintable(r.message));
    QVERIFY(!ProcessActions::changeNice(me, 5).success);
}

void TestActions::unsupportedSignalIsRefused() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    const ActionResult r = ProcessActions::sendSignal(p, SIGUSR1);
    const bool running = th::isRunning(pid);
    th::killAndReap(pid);
    QVERIFY(!r.success);
    QVERIFY(r.message.contains("supported signal list"));
    QVERIFY(running);
}

void TestActions::missingProcessIsRefused() {
    ProcessInfo ghost;
    ghost.pid = 4194000; // close to pid_max; not in use
    QVERIFY(!QFile::exists(QString("/proc/%1").arg(ghost.pid)));
    ghost.name = "ghost";
    ghost.startTime = 1;
    QVERIFY(!ProcessActions::sendSignal(ghost, SIGTERM).success);
    QVERIFY(!ProcessActions::changeNice(ghost, 5).success);
}

void TestActions::otherUsersProcessIsDenied() {
    if (::geteuid() == 0) {
        QSKIP("runs as root; permission checks only apply to normal users");
    }
    ProcessInfo target;
    bool found = false;
    ProcReader reader;
    for (const ProcessInfo &p : reader.read()) {
        if (p.user == "root" && p.pid > 1 && p.state != 'Z' && !p.cmdline.isEmpty()) {
            target = p;
            found = true;
            break;
        }
    }
    if (!found) {
        QSKIP("no root-owned process visible");
    }
    const ActionResult r = ProcessActions::sendSignal(target, SIGCONT); // harmless even if allowed
    QVERIFY(!r.success);
    QCOMPARE(r.errorNumber, EPERM);
    QVERIFY2(r.message.contains("not permitted"), qPrintable(r.message));
    const ActionResult n = ProcessActions::changeNice(target, 19);
    QVERIFY(!n.success);
}

void TestActions::pauseAndResume() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    QVERIFY(ProcessActions::sendSignal(p, SIGSTOP).success);
    const bool stopped = th::waitForState(pid, 'T');
    QVERIFY(ProcessActions::sendSignal(p, SIGCONT).success);
    const bool resumed = th::waitForState(pid, 'S');
    th::killAndReap(pid);
    QVERIFY(stopped);
    QVERIFY(resumed);
}

void TestActions::niceUpAllowedDownDenied() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    const ActionResult up = ProcessActions::changeNice(p, 10);
    errno = 0;
    const int now = ::getpriority(PRIO_PROCESS, id_t(pid));
    ActionResult down;
    if (::geteuid() != 0) {
        down = ProcessActions::changeNice(p, 0);
    }
    th::killAndReap(pid);
    QVERIFY2(up.success, qPrintable(up.message));
    QCOMPARE(now, 10);
    if (::geteuid() != 0) {
        QVERIFY(!down.success); // normal users can only lower priority
        QVERIFY2(down.errorNumber == EACCES || down.errorNumber == EPERM, qPrintable(down.message));
    }
}

void TestActions::niceRangeChecked() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    const ActionResult low = ProcessActions::changeNice(p, -21);
    const ActionResult high = ProcessActions::changeNice(p, 20);
    th::killAndReap(pid);
    QVERIFY(!low.success && low.message.contains("between -20 and 19"));
    QVERIFY(!high.success && high.message.contains("between -20 and 19"));
}

// /proc/<pid>/comm is cut at 15 bytes, which can split a UTF-8 character.
// The identity check must still recognise the process.
void TestActions::nameCutMidCharacterStillMatches() {
    QTemporaryDir dir;
    const QString link = dir.path() + "/" + QString::fromUtf8("éééééééé"); // 16 bytes
    QVERIFY(QFile::link("/bin/sleep", link));
    const pid_t pid = th::spawnExec({link.toLocal8Bit(), "60"});
    const QString cut = QString::fromUtf8(QString::fromUtf8("éééééééé").toUtf8().left(15));
    ProcessInfo p;
    const bool found = th::waitForName(pid, cut, p);
    const ActionResult r = found ? ProcessActions::sendSignal(p, SIGTERM) : ActionResult{};
    const bool exited = th::waitExit(pid, 2000);
    if (!exited) {
        th::killAndReap(pid);
    }
    QVERIFY(found);
    QVERIFY2(r.success, qPrintable(r.message));
    QVERIFY(exited);
}

// A pidfd refers to one process for its whole life: after that process exits,
// signals through it fail with ESRCH instead of reaching anything else.
void TestActions::heldHandleNeverHitsNewProcess() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    QString error;
    std::unique_ptr<VerifiedProcess> handle = ProcessActions::openVerified(p, &error);
    QVERIFY2(handle, qPrintable(error));
    th::killAndReap(pid);
    bool alive = true;
    QVERIFY(handle->checkAlive(&alive, &error));
    QVERIFY(!alive);
    const ActionResult r = handle->sendSignal(SIGTERM);
    QVERIFY(!r.success);
    QCOMPARE(r.errorNumber, ESRCH);
}

void TestActions::forcedPidReuseIsRefused() {
    if (::geteuid() != 0) {
        QSKIP("forcing PID reuse needs root (ns_last_pid); run this test as root");
    }
    // 1) A stale snapshot is refused after its PID was given to a new process.
    ProcessInfo old;
    const pid_t victim = startSleep(old);
    th::killAndReap(victim);
    const pid_t reused = forceSleepWithPid(victim);
    if (reused < 0) {
        QSKIP("could not force the kernel to reuse the PID");
    }
    ProcessInfo fresh;
    QVERIFY(th::waitForName(reused, "sleep", fresh));
    QCOMPARE(fresh.pid, old.pid);
    QVERIFY(fresh.startTime != old.startTime);
    const ActionResult r = ProcessActions::sendSignal(old, SIGKILL);
    const ActionResult n = ProcessActions::changeNice(old, 5);
    const bool stillRunning = th::isRunning(reused);
    th::killAndReap(reused);
    QVERIFY(!r.success);
    QVERIFY2(r.message.contains("no longer matches"), qPrintable(r.message));
    QVERIFY(!n.success);
    QVERIFY(stillRunning);

    // 2) A pidfd opened before the reuse cannot reach the new process.
    ProcessInfo first;
    const pid_t pid2 = startSleep(first);
    QString error;
    std::unique_ptr<VerifiedProcess> handle = ProcessActions::openVerified(first, &error);
    QVERIFY(handle);
    th::killAndReap(pid2);
    const pid_t reused2 = forceSleepWithPid(pid2);
    if (reused2 < 0) {
        QSKIP("could not force the kernel to reuse the PID (second part)");
    }
    const ActionResult k = handle->sendSignal(SIGKILL);
    QTest::qWait(100);
    const bool secondRunning = th::isRunning(reused2);
    th::killAndReap(reused2);
    QVERIFY(!k.success);
    QCOMPARE(k.errorNumber, ESRCH);
    QVERIFY(secondRunning);
}

void TestActions::stopExitsWithinTimeout() {
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    ActionController controller;
    QSignalSpy done(&controller, &ActionController::completed);
    QSignalSpy escalate(&controller, &ActionController::escalationRequired);
    QElapsedTimer timer;
    timer.start();
    QVERIFY(controller.startStop(single(p), 1000));
    int status = 0;
    QVERIFY(th::waitExit(pid, 1000, &status));
    const qint64 exitMs = timer.elapsed();
    QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 3000);
    const qint64 reportMs = timer.elapsed();
    QCOMPARE(escalate.count(), 0);
    QCOMPARE(WTERMSIG(status), SIGTERM);
    QVERIFY(done.first().first().toString().contains("Process exited after SIGTERM"));
    const QString log = th::auditLines().join('\n');
    QVERIFY(log.contains("SIGTERM accepted"));
    QVERIFY(log.contains("Process exited after SIGTERM"));
    qInfo("stop: process exited after %lld ms, result reported after %lld ms (timeout 1000 ms)", exitMs, reportMs);
}

void TestActions::stopEscalatesToKill() {
    const pid_t pid = th::spawnShell("trap '' TERM; while :; do sleep 0.2; done");
    ProcessInfo p;
    QVERIFY(th::waitForName(pid, "sh", p));
    QTest::qWait(100); // let the shell install the trap
    ActionController controller;
    QSignalSpy done(&controller, &ActionController::completed);
    QSignalSpy escalate(&controller, &ActionController::escalationRequired);
    QVERIFY(controller.startStop(single(p), 800));
    QTRY_COMPARE_WITH_TIMEOUT(escalate.count(), 1, 3000);
    QVERIFY(th::isRunning(pid)); // ignored SIGTERM
    controller.answerEscalation(true);
    QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 3000);
    int status = 0;
    QVERIFY(th::waitExit(pid, 2000, &status));
    QCOMPARE(WTERMSIG(status), SIGKILL);
    QVERIFY(done.first().first().toString().contains("SIGKILL accepted after TERM timeout"));
    QVERIFY(th::auditLines().join('\n').contains("\"action\":\"force-kill\""));
}

void TestActions::stopEscalationDeclined() {
    const pid_t pid = th::spawnShell("trap '' TERM; while :; do sleep 0.2; done");
    ProcessInfo p;
    QVERIFY(th::waitForName(pid, "sh", p));
    QTest::qWait(100);
    ActionController controller;
    QSignalSpy done(&controller, &ActionController::completed);
    QSignalSpy escalate(&controller, &ActionController::escalationRequired);
    QVERIFY(controller.startStop(single(p), 600));
    QTRY_COMPARE_WITH_TIMEOUT(escalate.count(), 1, 3000);
    controller.answerEscalation(false);
    QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 3000);
    const bool running = th::isRunning(pid);
    th::killAndReap(pid);
    QVERIFY(running);
    QVERIFY(done.first().first().toString().contains("escalation declined"));
}

void TestActions::stopGroupSkipsBlockedMembers() {
    ProcessInfo child;
    const pid_t pid = startSleep(child);
    ProcessInfo init;
    QVERIFY(th::findProcess(1, init));
    ProcessTarget group;
    group.displayName = "mixed group";
    group.kind = ProcessTarget::Kind::ApplicationGroup;
    group.appKey = "test";
    group.processes = {init, child};
    ActionController controller;
    QSignalSpy done(&controller, &ActionController::completed);
    QVERIFY(controller.startStop(group, 500));
    QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 3000);
    const QString summary = done.first().first().toString();
    int status = 0;
    QVERIFY(th::waitExit(pid, 2000, &status));
    QVERIFY2(summary.contains("PID 1 ") && summary.contains("Blocked"), qPrintable(summary));
    QVERIFY(summary.contains("Process exited after SIGTERM"));
    QCOMPARE(WTERMSIG(status), SIGTERM);
}

void TestActions::controllerRejectsBadOrBusyStarts() {
    ActionController controller;
    QVERIFY(!controller.startStop(ProcessTarget{}, 1000)); // empty target
    ProcessInfo p;
    const pid_t pid = startSleep(p);
    QVERIFY(!controller.startStop(single(p), 0));           // no timeout
    const pid_t stubborn = th::spawnShell("trap '' TERM; while :; do sleep 0.2; done");
    ProcessInfo s;
    QVERIFY(th::waitForName(stubborn, "sh", s));
    QTest::qWait(100);
    QSignalSpy done(&controller, &ActionController::completed);
    QVERIFY(controller.startStop(single(s), 1500));
    QVERIFY(controller.isBusy());
    QVERIFY(!controller.startStop(single(p), 1500));       // one action at a time
    th::killAndReap(stubborn);
    QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 4000);      // finishes once it sees the exit
    QVERIFY(!controller.isBusy());
    th::killAndReap(pid);
}

QTEST_MAIN(TestActions)
#include "test_actions.moc"
