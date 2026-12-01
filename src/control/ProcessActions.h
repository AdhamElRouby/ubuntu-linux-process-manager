#pragma once

#include "shared/ProcessInfo.h"

#include <QString>
#include <memory>

struct ActionResult {
    bool success = false;
    int errorNumber = 0; // errno value, or 0 for an application-level refusal
    QString message;
};

// owns a pidfd for one process identity. Keeping this handle alive across the
// graceful stop timeout ensures a later SIGKILL cannot target a reused PID.
class VerifiedProcess final {
public:
    ~VerifiedProcess();
    VerifiedProcess(const VerifiedProcess &) = delete;
    VerifiedProcess &operator=(const VerifiedProcess &) = delete;

    const ProcessInfo &snapshot() const { return snapshot_; }
    ActionResult sendSignal(int signal) const;
    bool checkAlive(bool *alive, QString *error) const;

private:
    friend class ProcessActions;
    VerifiedProcess(int pidfd, ProcessInfo snapshot);

    int pidfd_ = -1;
    ProcessInfo snapshot_;
};

class ProcessActions final {
public:
    // send one signal to one process, after verifying that the PID still refers
    // to the process represented by the ProcessInfo snapshot.
    static ActionResult sendSignal(const ProcessInfo &expected, int signal);

    // set one process's nice value. Identity is checked immediately before the
    // syscall, but setpriority() cannot take a pidfd (see the document notes).
    static ActionResult changeNice(const ProcessInfo &expected, int niceValue);

    // opens a pidfd and checks it against the caller's snapshot. The returned
    // handle retains that kernel process reference until it is destroyed.
    static std::unique_ptr<VerifiedProcess> openVerified(const ProcessInfo &expected, QString *errorMessage);

private:
    static bool isExpectedProcess(const ProcessInfo &expected, QString *errorMessage, int *errorNumber);
};
