#include "ActionController.h"

#include "SafetyPolicy.h"
#include "shared/AuditLog.h"

#include <csignal>
#include <utility>
#include <unistd.h>

ActionController::ActionController(QObject *parent) : QObject(parent) {
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &ActionController::termTimeout);
}

bool ActionController::isBusy() const {
    return timer_.isActive() || awaitingAnswer_;
}

void ActionController::record(const QString &action, const ProcessInfo &process, const QString &result) {
    QString error;
    if (!auditWrite(action, process.pid, process.name, result, &error)) {
        auditWarnings_ << QString("Audit write failed for PID %1: %2").arg(process.pid).arg(error);
    }
}

bool ActionController::startStop(const ProcessTarget &target, int timeoutMs) {
    if (isBusy() || !target.isValid() || timeoutMs <= 0) {
        return false;
    }

    waiting_.clear();
    results_.clear();
    auditWarnings_.clear();

    // operate only on this frozen vector. do not discover more members while
    // the action is running, even if the app grouper later finds new members.
    for (const ProcessInfo &snapshot : target.processes) {
        const SafetyFinding finding = SafetyPolicy::inspectForStop(snapshot, ::getpid());
        if (finding.blocked) {
            const QString result = "Blocked: " + finding.reason;
            results_ << QString("PID %1 (%2): %3").arg(snapshot.pid).arg(snapshot.name, result);
            record("stop", snapshot, result);
            continue;
        }

        QString openError;
        std::unique_ptr<VerifiedProcess> handle = ProcessActions::openVerified(snapshot, &openError);
        if (!handle) {
            const QString result = QString("Process identity/open verification failed: %1")
                                       .arg(openError);
            results_ << QString("PID %1 (%2): %3")
                            .arg(snapshot.pid).arg(snapshot.name, result);
            record("stop", snapshot, result);
            continue;
        }

        const ActionResult term = handle->sendSignal(SIGTERM);
        if (!term.success) {
            results_ << QString("PID %1 (%2): TERM failed: %3").arg(snapshot.pid).arg(snapshot.name, term.message);
            record("stop", snapshot, term.message);
            continue;
        }

        record("stop", snapshot, "SIGTERM accepted; waiting for graceful exit");
        emit statusChanged(QString("SIGTERM accepted for PID %1; waiting %2 ms.").arg(snapshot.pid).arg(timeoutMs));
        waiting_.push_back(Pending{std::move(handle)});
    }

    if (waiting_.empty()) {
        finish();
        return true;
    }
    timer_.start(timeoutMs);
    return true;
}

void ActionController::termTimeout() {
    std::vector<Pending> stillAlive;
    QStringList list;

    for (Pending &pending : waiting_) {
        bool alive = false;
        QString error;
        const ProcessInfo &snapshot = pending.process->snapshot();
        if (!pending.process->checkAlive(&alive, &error)) {
            const QString result = QString(
                "Failed to verify exit after SIGTERM; escalation was not attempted: %1").arg(error);
            results_ << QString("PID %1 (%2): %3").arg(snapshot.pid).arg(snapshot.name, result);
            record("stop", snapshot, result);
            // An unknown state is not evidence that escalation is safe.
            continue;
        }
        if (!alive) {
            const QString result = "Process exited after SIGTERM";
            results_ << QString("PID %1 (%2): %3").arg(snapshot.pid).arg(snapshot.name, result);
            record("stop", snapshot, result);
            continue;
        }

        const QString result =
            "SIGTERM accepted; process remains running after timeout; awaiting escalation choice";
        results_ << QString("PID %1 (%2): %3").arg(snapshot.pid).arg(snapshot.name, result);
        record("stop", snapshot, result);
        list << QString("%1 (PID %2)").arg(snapshot.name).arg(snapshot.pid);
        stillAlive.push_back(Pending{std::move(pending.process)});
    }
    waiting_ = std::move(stillAlive);

    if (waiting_.empty()) {
        finish();
        return;
    }

    awaitingAnswer_ = true;
    emit escalationRequired(list.join('\n'));
}

void ActionController::answerEscalation(bool sendKill) {
    if (!awaitingAnswer_) {
        return;
    }
    awaitingAnswer_ = false;

    for (Pending &pending : waiting_) {
        const ProcessInfo &snapshot = pending.process->snapshot();
        if (!sendKill) {
            const QString result =
                "Cancelled: process is still running; SIGKILL escalation was declined";
            results_ << QString("PID %1 (%2): escalation declined").arg(snapshot.pid).arg(snapshot.name);
            record("stop", snapshot, result);
            continue;
        }

        const ActionResult killed = pending.process->sendSignal(SIGKILL);
        const QString result = killed.success
            ? "SIGKILL accepted after TERM timeout"
            : QString("SIGKILL failed: %1").arg(killed.message);
        results_ << QString("PID %1 (%2): %3").arg(snapshot.pid).arg(snapshot.name, result);
        record("force-kill", snapshot, result);
    }

    waiting_.clear();
    finish();
}

void ActionController::finish() {
    const QString summary = results_.isEmpty()
        ? QString("No processes required action.")
        : results_.join('\n');
    QString message = summary;
    if (!auditWarnings_.isEmpty()) {
        message += "\n\n" + auditWarnings_.join('\n');
    }

    emit completed(message);
    results_.clear();
    auditWarnings_.clear();
}
