#include "processes/AppGrouper.h"

#include <QHash>
#include <QSet>

namespace {

// Shared catch-all cgroups (WSL, containers); split by process tree.
bool isCatchAllCgroup(const QString &cgroup) {
    return cgroup == "/" || cgroup == "/init.scope";
}

// Init systems and WSL helpers.
bool isLauncher(const ProcessInfo &p) {
    return p.name == "systemd" || p.name == "init" || p.name == "docker-init"
        || p.name == "SessionLeader"
        || p.name.startsWith("init-systemd(") || p.name.startsWith("Relay(");
}

// By name, not PID 2: on WSL PID 2 is WSL's init.
int findKthreadd(const QVector<ProcessInfo> &all) {
    for (const ProcessInfo &p : all) {
        if (p.name == "kthreadd" && p.cmdline.isEmpty()) {
            return p.pid;
        }
    }
    return -1;
}

struct Placement {
    QString key;
    AppCategory category;
};

Placement place(const ProcessInfo &p, int kthreadd, const QHash<int, const ProcessInfo *> &byPid) {
    if (kthreadd > 0 && (p.pid == kthreadd || p.ppid == kthreadd)) {
        return {"kernel", AppCategory::Kernel};
    }

    if (isCatchAllCgroup(p.cgroup)) {
        if (isLauncher(p)) {
            return {"system", AppCategory::Other};
        }
        // Climb until the parent is a launcher. A PID reused during one scan can make
        // two processes each other's parent, so climb at most once per process.
        const ProcessInfo *top = &p;
        for (qsizetype steps = 0; steps < byPid.size(); ++steps) {
            const ProcessInfo *parent = byPid.value(top->ppid, nullptr);
            if (!parent || parent->pid == top->pid || parent->cgroup != p.cgroup || isLauncher(*parent)) {
                break;
            }
            top = parent;
        }
        const AppCategory category = (!top->user.isEmpty() && top->user != "root")
                                         ? AppCategory::MyApps
                                         : AppCategory::Other;
        return {QString("tree:%1:%2").arg(top->pid).arg(top->startTime), category};
    }

    if (p.cgroup.contains("/system.slice/")) {
        return {p.cgroup, AppCategory::Services};
    }
    if (p.cgroup.contains("/app.slice/")) {
        return {p.cgroup, AppCategory::MyApps};
    }
    return {p.cgroup.isEmpty() ? QString("(unknown)") : p.cgroup, AppCategory::Other};
}

// Member the app is named after; skips single-child sh wrappers.
const ProcessInfo *topProcess(const AppGroup &group) {
    QSet<int> pids;
    QHash<int, QVector<const ProcessInfo *>> childrenOf;
    for (const ProcessInfo &p : group.processes) {
        pids.insert(p.pid);
    }
    const ProcessInfo *top = nullptr;
    for (const ProcessInfo &p : group.processes) {
        childrenOf[p.ppid].append(&p);
        if (!pids.contains(p.ppid) && (!top || p.pid < top->pid)) {
            top = &p;
        }
    }
    if (!top) {
        top = &group.processes.first();
    }

    while ((top->name == "sh" || top->name == "dash") && childrenOf.value(top->pid).size() == 1) {
        top = childrenOf.value(top->pid).first();
    }
    return top;
}

} // namespace

QString categoryName(AppCategory category) {
    switch (category) {
        case AppCategory::MyApps:   return "My apps";
        case AppCategory::Services: return "Services";
        case AppCategory::Kernel:   return "Kernel";
        case AppCategory::Other:    return "Other";
    }
    return {};
}

QString categoryType(AppCategory category) {
    switch (category) {
        case AppCategory::MyApps:   return "app";
        case AppCategory::Services: return "service";
        case AppCategory::Kernel:   return "kernel";
        case AppCategory::Other:    return "other";
    }
    return {};
}

QString processLabel(const ProcessInfo &p) {
    if (p.cmdline.isEmpty()) {
        return p.name; // kernel threads, or cmdline not readable
    }
    QString program = p.cmdline.section(' ', 0, 0).section('/', -1);
    while (program.startsWith('-')) {
        program.remove(0, 1); // login shells: "-bash"
    }
    while (program.endsWith(':')) {
        program.chop(1);      // "sshd: /usr/sbin/sshd -D"
    }
    if (program.isEmpty() || program == p.name || program == "init") {
        return p.name;
    }
    if (program.startsWith(p.name)) {
        return program;       // comm was cut at 15 chars
    }
    return QString("%1 (%2)").arg(p.name, program);
}

QVector<AppGroup> groupByApp(const QVector<ProcessInfo> &all) {
    QHash<int, const ProcessInfo *> byPid;
    for (const ProcessInfo &p : all) {
        byPid.insert(p.pid, &p);
    }
    const int kthreadd = findKthreadd(all);

    QVector<AppGroup> groups;
    QHash<QString, int> indexByKey; // keeps first-seen order

    for (const ProcessInfo &p : all) {
        const Placement where = place(p, kthreadd, byPid);

        auto it = indexByKey.constFind(where.key);
        int index;
        if (it == indexByKey.constEnd()) {
            index = groups.size();
            indexByKey.insert(where.key, index);
            AppGroup group;
            group.key = where.key;
            group.category = where.category;
            groups.append(group);
        } else {
            index = it.value();
        }

        AppGroup &group = groups[index];
        group.processes.append(p);
        group.cpu += p.cpu;
        group.mem += p.mem;
        group.threads += p.threads;
    }

    for (AppGroup &group : groups) {
        if (group.key == "kernel") {
            group.displayName = "Kernel threads";
        } else if (group.key == "system") {
            group.displayName = "System";
        } else {
            group.displayName = processLabel(*topProcess(group));
        }
        group.user = group.processes.first().user;
        for (const ProcessInfo &p : group.processes) {
            if (p.user != group.user) {
                group.user = "mixed";
                break;
            }
        }
    }
    return groups;
}
