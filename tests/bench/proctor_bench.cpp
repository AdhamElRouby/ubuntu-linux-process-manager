// Refresh-pipeline benchmark: how long each step of one refresh takes on this machine.
// Usage: QT_QPA_PLATFORM=offscreen proctor_bench [iterations=40] [--no-gui]
// Prints a readable table and "csv," lines for the report.
#include "control/ProcessActions.h"
#include "performance/PerformanceTab.h"
#include "performance/SystemStats.h"
#include "processes/AppGrouper.h"
#include "processes/ProcReader.h"
#include "processes/ProcessTree.h"
#include "processes/ProcessesTab.h"
#include "shared/Theme.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QPushButton>
#include <QThread>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>
#include <cstring>
#include <numeric>

namespace {

int g_processes = 0;

void report(const char *name, QVector<double> v) {
    std::sort(v.begin(), v.end());
    auto at = [&](double q) { return v[qMin(int(v.size()) - 1, int(q * (v.size() - 1) + 0.5))]; };
    const double mean = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    std::printf("%-30s mean %8.2f  median %8.2f  p95 %8.2f  max %8.2f ms\n", name, mean, at(0.5), at(0.95), v.last());
    std::printf("csv,%s,%d,%.3f,%.3f,%.3f,%.3f\n", name, g_processes, mean, at(0.5), at(0.95), v.last());
}

double ms(const QElapsedTimer &t) { return t.nsecsElapsed() / 1e6; }

void clickButton(QWidget &root, const QString &text) {
    for (QPushButton *b : root.findChildren<QPushButton *>()) {
        if (b->text() == text) {
            b->click();
        }
    }
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ProctorBench");
    QApplication::setApplicationName("ProctorBench");
    QApplication::setStyle("Fusion");
    Theme::loadFont();
    Theme::apply(Theme::Mode::Light);

    const int iterations = (argc > 1 && std::atoi(argv[1]) > 0) ? std::atoi(argv[1]) : 40;
    bool gui = true;
    for (int i = 1; i < argc; ++i) {
        gui &= std::strcmp(argv[i], "--no-gui") != 0;
    }

    ProcReader reader;
    SystemStats stats;
    reader.read();
    QVector<double> scan, sys, group, appTree, pidTree, search;
    QElapsedTimer t;
    for (int i = 0; i < iterations; ++i) {
        QThread::msleep(50);
        t.start();
        const QVector<ProcessInfo> list = reader.read();
        scan << ms(t);
        g_processes = list.size();
        t.start();
        stats.update(list);
        sys << ms(t);
        t.start();
        const QVector<AppGroup> groups = groupByApp(list);
        group << ms(t);
        t.start();
        const ProcessNode tree = buildAppTree(groups);
        appTree << ms(t);
        t.start();
        const ProcessNode pids = buildPidTree(list);
        pidTree << ms(t);
        t.start();
        filterTree(tree, "s");
        search << ms(t);
    }
    std::printf("Refresh pipeline, %d processes, %d iterations\n", g_processes, iterations);
    report("scan /proc (ProcReader)", scan);
    report("system stats", sys);
    report("group by app", group);
    report("build app tree", appTree);
    report("build PID tree", pidTree);
    report("search filter", search);
    QVector<double> backend;
    for (int i = 0; i < iterations; ++i) {
        backend << scan[i] + sys[i] + group[i] + appTree[i];
    }
    report("total backend per refresh", backend);

    // Action latency: identity check + pidfd + signal, on a sleeping child (SIGSTOP then SIGCONT).
    {
        const pid_t child = ::fork();
        if (child == 0) {
            ::execl("/bin/sleep", "sleep", "120", static_cast<char *>(nullptr));
            ::_exit(127);
        }
        QThread::msleep(200);
        ProcessInfo target;
        for (const ProcessInfo &p : reader.read()) {
            if (p.pid == child) {
                target = p;
            }
        }
        QVector<double> signalMs;
        for (int i = 0; i < 200; ++i) {
            t.start();
            ProcessActions::sendSignal(target, i % 2 ? SIGCONT : SIGSTOP);
            signalMs << ms(t);
        }
        ::kill(child, SIGKILL);
        ::waitpid(child, nullptr, 0);
        report("action: verify + send signal", signalMs);
    }

    if (gui) {
        ProcessesTab tab;
        tab.resize(1180, 700);
        tab.show();
        tab.updateProcesses(reader.read());
        QApplication::processEvents();
        QVector<double> listUi, graphUi, perfUi;
        for (int i = 0; i < iterations; ++i) {
            const QVector<ProcessInfo> list = reader.read();
            t.start();
            tab.updateProcesses(list);
            QApplication::processEvents();
            listUi << ms(t);
        }
        clickButton(tab, "Graph");
        QApplication::processEvents();
        for (int i = 0; i < iterations; ++i) {
            const QVector<ProcessInfo> list = reader.read();
            t.start();
            tab.updateProcesses(list);
            QApplication::processEvents();
            graphUi << ms(t);
        }
        tab.hide();
        PerformanceTab perf(&stats);
        perf.resize(1180, 700);
        perf.show();
        QApplication::processEvents();
        for (int i = 0; i < iterations; ++i) {
            const QVector<ProcessInfo> list = reader.read();
            t.start();
            stats.update(list);
            QApplication::processEvents();
            perfUi << ms(t);
        }
        report("UI update: list view", listUi);
        report("UI update: graph view", graphUi);
        report("UI update: performance tab", perfUi);
    }
    return 0;
}
