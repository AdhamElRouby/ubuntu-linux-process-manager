#pragma once
#include <QString>
#include <QtGlobal>

// One process's data. Filled by Part A, used by everyone.
// Change only after the team agrees.
struct ProcessInfo {
    int      pid = 0;
    int      ppid = 0;
    QString  name;          // short name (from /proc/<pid>/stat or status)
    QString  user;          // owner username
    QString  cmdline;       // full command line
    QString  cgroup;        // e.g. /user.slice/.../app-gnome-firefox-1234.scope
    char     state = '?';   // R, S, D, Z, T, I ...
    double   cpu = 0.0;     // CPU usage in %
    qint64   mem = 0;       // resident memory (RSS) in bytes
    int      nice = 0;      // -20 .. 19
    int      threads = 0;   // number of threads
    quint64  startTime = 0; // start time in clock ticks (for PID-reuse check)
};
