#include "processes/ProcReader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>

#include <pwd.h>
#include <unistd.h>

namespace {

QByteArray readFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll(); // Qt reads until EOF even though /proc files report size 0
}

// Sum of the first 8 numbers of the "cpu" line in /proc/stat
// (user nice system idle iowait irq softirq steal).
quint64 readTotalTicks() {
    const QByteArray data = readFile("/proc/stat");
    const QByteArray firstLine = data.left(data.indexOf('\n'));
    const QList<QByteArray> fields = firstLine.simplified().split(' ');
    quint64 total = 0;
    for (int i = 1; i < fields.size() && i <= 8; ++i) {
        total += fields[i].toULongLong();
    }
    return total;
}

// /proc/<pid>/stat: "pid (name) state ppid ...".
// The name may contain spaces or ')', so split after the LAST ')'.
bool parseStat(const QByteArray &data, ProcessInfo &p, quint64 &cpuTicks) {
    const int open = data.indexOf('(');
    const int close = data.lastIndexOf(')');
    if (open < 0 || close < open) {
        return false;
    }
    p.name = QString::fromUtf8(data.mid(open + 1, close - open - 1));

    // fields[0] is field 3 of the man page (state); field N is fields[N - 3].
    const QList<QByteArray> fields = data.mid(close + 2).trimmed().split(' ');
    if (fields.size() < 20) {
        return false;
    }
    p.state = fields[0].isEmpty() ? '?' : fields[0].at(0);
    p.ppid = fields[1].toInt();                                       // 4
    cpuTicks = fields[11].toULongLong() + fields[12].toULongLong();  // 14 utime + 15 stime
    p.nice = fields[16].toInt();                                      // 19
    p.threads = fields[17].toInt();                                   // 20
    p.startTime = fields[19].toULongLong();                           // 22
    return true;
}

// "Uid:\t1000\t1000\t1000\t1000" -> 1000 (real UID)
bool parseUid(const QByteArray &status, uint &uid) {
    const int start = status.indexOf("\nUid:");
    if (start < 0) {
        return false;
    }
    QByteArray line = status.mid(start + 5);
    line = line.left(line.indexOf('\n'));
    bool ok = false;
    uid = line.simplified().split(' ').value(0).toUInt(&ok);
    return ok;
}

// cgroup v2: "0::/path". Falls back to the systemd line on cgroup v1.
QString parseCgroup(const QByteArray &data) {
    static const QByteArray v1Marker = ":name=systemd:";
    QString fallback;
    for (const QByteArray &line : data.split('\n')) {
        if (line.startsWith("0::")) {
            return QString::fromUtf8(line.mid(3));
        }
        const int at = line.indexOf(v1Marker);
        if (at >= 0) {
            fallback = QString::fromUtf8(line.mid(at + v1Marker.size()));
        }
    }
    return fallback;
}

} // namespace

ProcReader::ProcReader() {
    const long size = sysconf(_SC_PAGESIZE);
    if (size > 0) {
        pageSize_ = size;
    }
}

QString ProcReader::username(uint uid) {
    auto it = userCache_.constFind(uid);
    if (it != userCache_.constEnd()) {
        return it.value();
    }
    const passwd *pw = getpwuid(uid);
    const QString name = pw ? QString::fromLocal8Bit(pw->pw_name) : QString::number(uid);
    userCache_.insert(uid, name);
    return name;
}

QVector<ProcessInfo> ProcReader::read() {
    if (!QFileInfo::exists("/proc/self/stat")) {
        return readFake();
    }

    const quint64 totalTicks = readTotalTicks();
    const quint64 elapsed = (prevTotalTicks_ > 0 && totalTicks > prevTotalTicks_)
                                ? totalTicks - prevTotalTicks_
                                : 0;

    QHash<QPair<int, quint64>, quint64> ticksNow;
    QVector<ProcessInfo> result;

    const QStringList entries = QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::NoSort);
    result.reserve(entries.size());

    for (const QString &entry : entries) {
        bool isPid = false;
        const int pid = entry.toInt(&isPid);
        if (!isPid) {
            continue; // not a process folder (e.g. /proc/sys)
        }
        const QString base = "/proc/" + entry + "/";

        ProcessInfo p;
        p.pid = pid;
        quint64 cpuTicks = 0;
        if (!parseStat(readFile(base + "stat"), p, cpuTicks)) {
            continue; // the process exited while we were reading
        }

        const QList<QByteArray> statm = readFile(base + "statm").split(' ');
        if (statm.size() >= 2) {
            p.mem = statm[1].toLongLong() * pageSize_; // RSS is in pages
        }

        uint uid = 0;
        if (parseUid(readFile(base + "status"), uid)) {
            p.user = username(uid);
        }

        QByteArray cmdline = readFile(base + "cmdline");
        cmdline.replace('\0', ' ');
        p.cmdline = QString::fromUtf8(cmdline).trimmed();

        p.cgroup = parseCgroup(readFile(base + "cgroup"));

        // CPU % = share of all CPU time used since the previous read.
        const QPair<int, quint64> key(pid, p.startTime);
        ticksNow.insert(key, cpuTicks);
        auto prev = prevTicks_.constFind(key);
        if (elapsed > 0 && prev != prevTicks_.constEnd() && cpuTicks >= prev.value()) {
            p.cpu = 100.0 * double(cpuTicks - prev.value()) / double(elapsed);
        }

        result.append(p);
    }

    prevTicks_ = ticksNow; // processes that exited are dropped here
    prevTotalTicks_ = totalTicks;
    return result;
}

// ---------------------------------------------------------------------------
// Fake data so the UI can be developed on machines without /proc.

QVector<ProcessInfo> ProcReader::readFake() {
    if (fake_.isEmpty()) {
        const QString user = "/user.slice/user-1000.slice/user@1000.service";
        auto add = [this](int pid, int ppid, const QString &name, const QString &owner,
                          const QString &cgroup, qint64 memMb, int threads, const QString &cmd) {
            ProcessInfo p;
            p.pid = pid;
            p.ppid = ppid;
            p.name = name;
            p.user = owner;
            p.cgroup = cgroup;
            p.state = 'S';
            p.mem = memMb * 1024 * 1024;
            p.threads = threads;
            p.cmdline = cmd;
            p.startTime = quint64(pid) * 10;
            fake_.append(p);
        };
        add(1, 0, "systemd", "root", "/init.scope", 12, 1, "/sbin/init splash");
        add(2, 0, "kthreadd", "root", "/", 0, 1, "");
        add(3, 2, "rcu_gp", "root", "/", 0, 1, "");
        add(14, 2, "kworker/0:1", "root", "/", 0, 1, "");
        add(15, 2, "kworker/1:0", "root", "/", 0, 1, "");
        add(300, 1, "systemd-journald", "root", "/system.slice/systemd-journald.service", 20, 1, "/lib/systemd/systemd-journald");
        add(800, 1, "sshd", "root", "/system.slice/ssh.service", 6, 1, "sshd: /usr/sbin/sshd -D");
        add(950, 1, "nginx", "root", "/system.slice/nginx.service", 8, 1, "nginx: master process");
        add(951, 950, "nginx", "www-data", "/system.slice/nginx.service", 5, 1, "nginx: worker process");
        add(952, 950, "nginx", "www-data", "/system.slice/nginx.service", 5, 1, "nginx: worker process");
        add(1000, 1, "systemd", "alice", user + "/init.scope", 10, 1, "/lib/systemd/systemd --user");
        add(1100, 1000, "gnome-shell", "alice", user + "/session.slice/org.gnome.Shell@wayland.service", 310, 20, "/usr/bin/gnome-shell");
        add(1234, 1100, "firefox", "alice", user + "/app.slice/snap.firefox.firefox-ab12.scope", 450, 87, "/snap/firefox/current/usr/lib/firefox/firefox");
        add(1301, 1234, "Web Content", "alice", user + "/app.slice/snap.firefox.firefox-ab12.scope", 210, 25, "firefox -contentproc");
        add(1302, 1234, "Web Content", "alice", user + "/app.slice/snap.firefox.firefox-ab12.scope", 180, 25, "firefox -contentproc");
        add(1500, 1100, "gnome-terminal-", "alice", user + "/app.slice/app-gnome-org.gnome.Terminal-777.scope", 60, 5, "/usr/libexec/gnome-terminal-server");
        add(1510, 1500, "bash", "alice", user + "/app.slice/app-gnome-org.gnome.Terminal-777.scope", 5, 1, "bash");
        add(1620, 1510, "python3", "alice", user + "/app.slice/app-gnome-org.gnome.Terminal-777.scope", 1200, 4, "python3 train.py");
        add(1700, 1100, "code", "alice", user + "/app.slice/app-gnome-code-4321.scope", 400, 30, "/usr/share/code/code");
        add(1701, 1700, "code", "alice", user + "/app.slice/app-gnome-code-4321.scope", 300, 15, "/usr/share/code/code --type=renderer");
    }

    // Wiggle CPU so the UI visibly updates.
    auto *rng = QRandomGenerator::global();
    for (ProcessInfo &p : fake_) {
        p.cpu = (p.pid == 1620) ? 30.0 + rng->bounded(20.0) : rng->bounded(3.0);
        p.state = (p.pid == 1620) ? 'R' : 'S';
    }
    return fake_;
}
