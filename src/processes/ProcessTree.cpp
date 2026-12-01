#include "processes/ProcessTree.h"

#include <QHash>

#include <functional>

namespace {

ProcessNode makeProcessNode(const ProcessInfo &p) {
    ProcessNode node;
    node.kind = ProcessNode::Kind::Process;
    node.key = processKey(p);
    node.label = processLabel(p);
    node.user = p.user;
    node.cpu = p.cpu;
    node.mem = p.mem;
    node.threads = p.threads;
    node.count = 1;
    node.info = p;
    return node;
}

ProcessNode makeRoot() {
    ProcessNode root;
    root.kind = ProcessNode::Kind::Root;
    root.key = "root";
    root.label = "This computer";
    return root;
}

void addTotals(ProcessNode &parent, const ProcessNode &child) {
    parent.cpu += child.cpu;
    parent.mem += child.mem;
    parent.threads += child.threads;
    parent.count += child.count;
}

bool matches(const ProcessNode &node, const QString &text) {
    if (node.label.contains(text, Qt::CaseInsensitive)) {
        return true;
    }
    if (node.kind != ProcessNode::Kind::Process) {
        return false;
    }
    return QString::number(node.info.pid) == text
        || node.user.contains(text, Qt::CaseInsensitive);
}

// Returns true if the node should stay. Trims node.children in place.
bool filterNode(ProcessNode &node, const QString &text) {
    if (matches(node, text)) {
        return true; // keep the node with all its children
    }
    QVector<ProcessNode> kept;
    for (ProcessNode &child : node.children) {
        if (filterNode(child, text)) {
            kept.append(child);
        }
    }
    node.children = kept;
    return !kept.isEmpty(); // keep as a path to a match
}

} // namespace

QString formatBytes(qint64 bytes) {
    const double kb = 1024.0, mb = kb * 1024, gb = mb * 1024;
    if (bytes >= gb) return QString::number(bytes / gb, 'f', 1) + " GB";
    if (bytes >= mb) return QString::number(bytes / mb, 'f', 0) + " MB";
    if (bytes >= kb) return QString::number(bytes / kb, 'f', 0) + " KB";
    return bytes > 0 ? QString::number(bytes) + " B" : QString("—");
}

QString processKey(const ProcessInfo &p) {
    return QString("pid:%1:%2").arg(p.pid).arg(p.startTime);
}

QString appKey(const AppGroup &group) {
    return "app:" + group.key;
}

ProcessNode buildAppTree(const QVector<AppGroup> &groups) {
    ProcessNode root = makeRoot();

    const AppCategory order[] = {AppCategory::MyApps, AppCategory::Services,
                                 AppCategory::Kernel, AppCategory::Other};
    for (AppCategory category : order) {
        ProcessNode categoryNode;
        categoryNode.kind = ProcessNode::Kind::Category;
        categoryNode.key = "cat:" + categoryType(category);
        categoryNode.label = categoryName(category);

        for (const AppGroup &group : groups) {
            if (group.category != category) {
                continue;
            }
            ProcessNode app;
            app.kind = ProcessNode::Kind::App;
            app.key = appKey(group);
            app.label = group.displayName;
            app.user = group.user;
            app.type = categoryType(category);
            for (const ProcessInfo &p : group.processes) {
                const ProcessNode child = makeProcessNode(p);
                addTotals(app, child);
                app.children.append(child);
            }
            addTotals(categoryNode, app);
            categoryNode.children.append(app);
        }

        if (!categoryNode.children.isEmpty()) {
            addTotals(root, categoryNode);
            root.children.append(categoryNode);
        }
    }
    return root;
}

ProcessNode buildPidTree(const QVector<ProcessInfo> &processes) {
    QHash<int, int> indexByPid;
    for (int i = 0; i < processes.size(); ++i) {
        indexByPid.insert(processes[i].pid, i);
    }

    QHash<int, QVector<int>> childrenOf; // pid -> indexes of its children
    QVector<int> tops;                   // parent missing (PPID 0 or already exited)
    for (int i = 0; i < processes.size(); ++i) {
        const ProcessInfo &p = processes[i];
        if (p.ppid != p.pid && indexByPid.contains(p.ppid)) {
            childrenOf[p.ppid].append(i);
        } else {
            tops.append(i);
        }
    }

    std::function<ProcessNode(int)> build = [&](int index) {
        ProcessNode node = makeProcessNode(processes[index]);
        for (int child : childrenOf.value(processes[index].pid)) {
            node.children.append(build(child));
        }
        return node;
    };

    ProcessNode root = makeRoot();
    for (int index : tops) {
        root.children.append(build(index));
    }
    for (const ProcessInfo &p : processes) {
        root.cpu += p.cpu;
        root.mem += p.mem;
        root.threads += p.threads;
    }
    root.count = processes.size();
    return root;
}

ProcessNode filterTree(ProcessNode root, const QString &text) {
    const QString needle = text.trimmed();
    if (needle.isEmpty()) {
        return root;
    }
    filterNode(root, needle); // the root always stays, even if empty
    return root;
}
