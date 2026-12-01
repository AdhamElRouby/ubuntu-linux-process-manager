#pragma once
#include <QString>

// Append one JSON line to ~/.local/share/lpm/audit.log.
// Returns false and fills errorMessage when the directory, file, or write fails.
bool auditWrite(const QString &action,
                int pid,
                const QString &name,
                const QString &result,
                QString *errorMessage = nullptr);
