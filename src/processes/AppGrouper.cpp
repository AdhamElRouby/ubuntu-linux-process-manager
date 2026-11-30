#include "processes/AppGrouper.h"

#include <QHash>
#include <QSet>

namespace {

AppCategory categorize(const ProcessInfo &p) {
    if (p.pid == 2 || p.ppid == 2) {
        return AppCategory::Kernel; // kthreadd and its children
    }
    if (p.cgroup.contains("/system.slice/")) {
        return AppCategory::Services;
    }
    if (p.cgroup.contains("/app.slice/")) {
        return AppCategory::MyApps;
    }
    return AppCategory::Other;
}

// The member whose parent is not in the group (lowest PID if several).
const ProcessInfo *topProcess(const AppGroup &group) {
    QSet<int> pids;
    for (const ProcessInfo &p : group.processes) {
        pids.insert(p.pid);
    }
    const ProcessInfo *top = nullptr;
    for (const ProcessInfo &p : group.processes) {
        if (!pids.contains(p.ppid) && (!top || p.pid < top->pid)) {
            top = &p;
        }
    }
    return top ? top : &group.processes.first();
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

QVector<AppGroup> groupByApp(const QVector<ProcessInfo> &all) {
    QVector<AppGroup> groups;
    QHash<QString, int> indexByKey; // keeps first-seen order

    for (const ProcessInfo &p : all) {
        const AppCategory category = categorize(p);
        QString key = (category == AppCategory::Kernel) ? QString("kernel") : p.cgroup;
        if (key.isEmpty()) {
            key = "(unknown)";
        }

        auto it = indexByKey.constFind(key);
        int index;
        if (it == indexByKey.constEnd()) {
            index = groups.size();
            indexByKey.insert(key, index);
            AppGroup group;
            group.key = key;
            group.category = category;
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
        group.displayName = (group.category == AppCategory::Kernel)
                                ? QString("Kernel threads")
                                : topProcess(group)->name;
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
