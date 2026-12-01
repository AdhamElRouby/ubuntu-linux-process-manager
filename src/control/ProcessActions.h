#pragma once

#include "shared/ProcessInfo.h"

#include <QString>

struct ActionResult {
    bool success = false;
    int errorNumber = 0; // errno value, or 0 for an application-level refusal
    QString message;
};

class ProcessActions final {
public:
    // Send one signal to one process, after verifying that the PID still refers
    // to the process represented by the ProcessInfo snapshot.
    static ActionResult sendSignal(const ProcessInfo &expected, int signal);

    // Set one process's nice value. Identity is checked immediately before the
    // syscall, but setpriority() cannot take a pidfd (see the document notes).
    static ActionResult changeNice(const ProcessInfo &expected, int niceValue);

private:
    static bool isExpectedProcess(const ProcessInfo &expected, QString *errorMessage, int *errorNumber);
};
