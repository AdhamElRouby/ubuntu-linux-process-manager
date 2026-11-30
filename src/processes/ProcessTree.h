#pragma once
#include "processes/AppGrouper.h"
#include "shared/ProcessInfo.h"

#include <QString>
#include <QVector>

// One row in the list / one box in the graph.
struct ProcessNode {
    enum class Kind { Root, Category, App, Process };

    Kind kind = Kind::Process;
    QString key;        // stable id: "root", "cat:app", "app:<cgroup>", "pid:<pid>:<startTime>"
    QString label;      // "My apps", "firefox", ...
    QString user;
    QString type;       // App rows: "app", "service", "kernel", "other"
    double cpu = 0.0;   // own value, or sum for App/Category/Root
    qint64 mem = 0;
    int threads = 0;
    int count = 0;      // processes inside (1 for a process)
    ProcessInfo info;   // only for Kind::Process
    QVector<ProcessNode> children;
};

QString processKey(const ProcessInfo &p);
QString appKey(const AppGroup &group);

// This computer -> categories -> apps -> processes
ProcessNode buildAppTree(const QVector<AppGroup> &groups);

// This computer -> parent/child tree by PPID
ProcessNode buildPidTree(const QVector<ProcessInfo> &processes);

// Keeps matching nodes (with all their children) and the path to them.
// Matches name (contains), user (contains) or PID (exact). Empty text = unchanged.
ProcessNode filterTree(ProcessNode root, const QString &text);
