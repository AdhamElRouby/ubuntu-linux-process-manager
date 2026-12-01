#pragma once
#include <QString>
#include <QtGlobal>

// One CPU or memory threshold on one process or one app (session only).
struct AlertRule {
    enum class Target { Process, App };
    enum class Metric { Cpu, Memory };

    int      id = 0;                // unique, assigned by AlertManager

    // What to watch
    Target   target = Target::Process;
    int      pid = 0;               // Process only
    quint64  startTime = 0;         // Process only (PID-reuse check)
    QString  appKey;                // App only (AppGroup::key)
    QString  displayName;           // shown in the notification

    // Condition
    Metric   metric = Metric::Cpu;
    double   threshold = 0.0;       // CPU: percent · Memory: bytes
    int      sustainSec = 5;        // must stay above this long

    // Runtime state (updated by AlertManager every tick)
    int      secondsAbove = 0;      // counter toward sustainSec
    bool     fired = false;         // true until value drops below the re-arm level
};
