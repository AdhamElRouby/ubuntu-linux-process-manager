#pragma once
#include <QString>

// Audit log (Part C implements, Part B calls after every action).
// Appends one JSON line to ~/.local/share/lpm/audit.log
// Example: auditWrite("stop", 1234, "firefox", "exited");
void auditWrite(const QString &action, int pid, const QString &name, const QString &result);
