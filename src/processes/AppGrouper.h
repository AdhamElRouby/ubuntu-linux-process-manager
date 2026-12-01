#pragma once
#include "shared/ProcessInfo.h"

#include <QString>
#include <QVector>

enum class AppCategory { MyApps, Services, Kernel, Other };

QString categoryName(AppCategory category); // "My apps"
QString categoryType(AppCategory category); // "app"

// Processes that share one cgroup = one app.
struct AppGroup {
    QString key;          // full cgroup path ("kernel" for kernel threads)
    QString displayName;  // name of the group's top process, e.g. "firefox"
    AppCategory category = AppCategory::Other;
    QVector<ProcessInfo> processes;
    QString user;         // owner if all members share one, else "mixed"
    double cpu = 0.0;     // sums of the members
    qint64 mem = 0;
    int threads = 0;
};

QVector<AppGroup> groupByApp(const QVector<ProcessInfo> &all);

// Display name: comm + program from cmdline, e.g. "MainThread (node)".
QString processLabel(const ProcessInfo &p);
