#pragma once
// Shared helpers for the Proctor tests: real child processes, /proc state, temporary HOME.
#include "processes/ProcReader.h"
#include "shared/ProcessInfo.h"

#include <QByteArray>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QString>
#include <QTemporaryDir>
#include <QThread>

#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace th {

// Runs `sh -c script` in a child process (own process group).
inline pid_t spawnShell(const QByteArray &script) {
    const pid_t pid = ::fork();
    if (pid == 0) {
        ::setpgid(0, 0);
        ::execl("/bin/sh", "sh", "-c", script.constData(), static_cast<char *>(nullptr));
        ::_exit(127);
    }
    return pid;
}

// Runs argv[0] with the given arguments in a child process.
inline pid_t spawnExec(const std::vector<QByteArray> &argv) {
    std::vector<char *> args;
    for (const QByteArray &a : argv) {
        args.push_back(const_cast<char *>(a.constData()));
    }
    args.push_back(nullptr);
    const pid_t pid = ::fork();
    if (pid == 0) {
        ::setpgid(0, 0);
        ::execv(args[0], args.data());
        ::_exit(127);
    }
    return pid;
}

inline pid_t spawnSleep(int seconds = 60) {
    return spawnExec({"/bin/sleep", QByteArray::number(seconds)});
}

// Raw /proc/<pid>/comm without the trailing newline (spaces inside the name are kept).
inline QString commOf(pid_t pid) {
    QFile f(QString("/proc/%1/comm").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    QByteArray data = f.readAll();
    if (data.endsWith('\n')) {
        data.chop(1);
    }
    return QString::fromUtf8(data);
}

// State letter from /proc/<pid>/stat, or 0 if the process is gone.
inline char stateOf(pid_t pid) {
    QFile f(QString("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) {
        return 0;
    }
    const QByteArray data = f.readAll();
    const int close = data.lastIndexOf(')');
    return (close > 0 && close + 2 < data.size()) ? data.at(close + 2) : 0;
}

// A child that has exited but is not reaped yet counts as not running.
inline bool isRunning(pid_t pid) {
    const char s = stateOf(pid);
    return s != 0 && s != 'Z' && s != 'X';
}

inline bool findProcess(pid_t pid, ProcessInfo &out) {
    ProcReader reader;
    for (const ProcessInfo &p : reader.read()) {
        if (p.pid == pid) {
            out = p;
            return true;
        }
    }
    return false;
}

// Waits until the child has exec'd `name`, then returns its ProcReader snapshot.
inline bool waitForName(pid_t pid, const QString &name, ProcessInfo &out, int timeoutMs = 3000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        if (commOf(pid) == name && findProcess(pid, out) && out.name == name) {
            return true;
        }
        QThread::msleep(10);
    }
    return false;
}

inline bool waitForState(pid_t pid, char state, int timeoutMs = 3000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        if (stateOf(pid) == state) {
            return true;
        }
        QThread::msleep(10);
    }
    return false;
}

// Reaps a child. Returns true once it has exited (status in *status).
inline bool waitExit(pid_t pid, int timeoutMs, int *status = nullptr) {
    QElapsedTimer t;
    t.start();
    do {
        int st = 0;
        const pid_t r = ::waitpid(pid, &st, WNOHANG);
        if (r == pid) {
            if (status) {
                *status = st;
            }
            return true;
        }
        if (r < 0) {
            return true; // not our child any more
        }
        QThread::msleep(5);
    } while (t.elapsed() < timeoutMs);
    return false;
}

// Kills the child and everything it started (each child leads its own process group).
inline void killAndReap(pid_t pid) {
    if (pid > 0) {
        ::kill(-pid, SIGKILL);
        ::kill(pid, SIGKILL);
        ::waitpid(pid, nullptr, 0);
    }
}

// Points HOME at a fresh temporary directory, so the audit log never touches the real one.
class TempHome {
public:
    TempHome() : old_(qgetenv("HOME")) { qputenv("HOME", dir_.path().toLocal8Bit()); }
    ~TempHome() { qputenv("HOME", old_); }
    QString path() const { return dir_.path(); }
    QString auditPath() const { return dir_.path() + "/.local/share/lpm/audit.log"; }

private:
    QTemporaryDir dir_;
    QByteArray old_;
};

inline QStringList auditLines() {
    QFile f(QDir::homePath() + "/.local/share/lpm/audit.log");
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
}

// Synthetic process for logic tests.
inline ProcessInfo fake(int pid, int ppid, const QString &name, const QString &cgroup = "/",
                        const QString &user = "alice", double cpu = 0.0, qint64 mem = 0,
                        const QString &cmdline = QString()) {
    ProcessInfo p;
    p.pid = pid;
    p.ppid = ppid;
    p.name = name;
    p.cgroup = cgroup;
    p.user = user;
    p.cpu = cpu;
    p.mem = mem;
    p.threads = 1;
    p.state = 'S';
    p.startTime = quint64(pid) * 100;
    p.cmdline = cmdline.isNull() ? name : cmdline;
    return p;
}

} // namespace th
