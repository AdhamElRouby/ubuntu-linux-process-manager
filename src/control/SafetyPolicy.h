#pragma once

#include "shared/ProcessInfo.h"

#include <QString>

struct SafetyFinding {
    bool blocked = false;
    QString reason;
    QString warning;
};

// policy for destructive actions. ProcessActions still performs the
// final identity and PID checks immediately before a Linux operation.
class SafetyPolicy final {
public:
    static SafetyFinding inspectForStop(const ProcessInfo &process, int lpmPid);
    static SafetyFinding inspectForForceKill(const ProcessInfo &process, int lpmPid);
};
