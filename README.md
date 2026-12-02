# Proctor: Your Linux Process Manager for Ubuntu Distribution

Proctor is a desktop process manager for Ubuntu with three tabs: Processes (a live list or graph of processes, by app or by process, with search), Performance (live CPU, memory, disk and network graphs) and Activity (a filterable log of every action taken). Double-click any process to stop it, pause it or change its priority, and Proctor will warn you before you touch anything important.

## 1. Install (Ubuntu)
```bash
sudo apt install build-essential cmake qt6-base-dev
```

## 2. Build & run
```bash
make run
```

## Project structure

```
lpm/
├─ CMakeLists.txt                  build config (add every new .cpp/.h here)
├─ Makefile                        shortcuts: make build | make run | make clean
├─ README.md
├─ resources/                      logo, Inter fonts, resources.qrc
└─ src/
   ├─ main.cpp                     app entry point
   ├─ MainWindow.h/.cpp            main window, tabs, wires monitor → tabs/alerts
   │
   ├─ shared/                      shared types, theme, audit log
   │  ├─ ProcessInfo.h             struct with one process's data
   │  ├─ ProcessTarget.h           what a control window shows: one process or one app
   │  ├─ ProcessState.h            full name for a state letter (R, S, D, Z ...)
   │  ├─ Theme.h/.cpp              light/dark palette, stylesheet, fonts, icons
   │  └─ AuditLog.h/.cpp           auditWrite(...) → audit.log
   │
   ├─ processes/                   Processes tab
   │  ├─ ProcessesTab.h/.cpp       tab layout: toggles, search, views, opens control windows
   │  ├─ ProcReader.h/.cpp         reads /proc → QVector<ProcessInfo> (fake data off Linux)
   │  ├─ ProcessMonitor.h/.cpp     samples every 1 s, emits processesUpdated
   │  ├─ AppGrouper.h/.cpp         groups processes into apps by cgroup
   │  ├─ ProcessTree.h/.cpp        builds the app tree / PPID tree for the views
   │  ├─ ProcessListView.h/.cpp    list view (QTreeView)
   │  ├─ ProcessGraphView.h/.cpp   graph view (QGraphicsView)
   │  └─ TargetPreviewDialog.h/.cpp temporary stand-in for ControlWindow (unused)
   │
   ├─ control/                     Control window + actions + safety
   │  ├─ ControlWindow.h/.cpp      details, nice, signal buttons, alerts section
   │  ├─ ProcessActions.h/.cpp     pidfd-verified signals and setpriority
   │  ├─ ActionController.h/.cpp   Stop workflow: TERM → wait → ask → KILL
   │  ├─ SafetyPolicy.h/.cpp       blocked / protected processes, warnings
   │  └─ SignalCatalog.h/.cpp      list of supported signals
   │
   ├─ alerts/                      CPU / memory threshold alerts (session only)
   │  ├─ AlertRule.h               one rule: target, metric, threshold
   │  ├─ AlertManager.h/.cpp       checks rules every tick, fires once, re-arms at 90 %
   │  └─ Notifier.h/.cpp           desktop notification (D-Bus) + audit log entry
   │
   ├─ performance/                 Performance tab + top stats bar
   │  ├─ PerformanceTab.h/.cpp     CPU / memory / disk / network cards + top consumers
   │  ├─ SystemStats.h/.cpp        reads /proc/stat, meminfo, loadavg, diskstats, net/dev; 60 s history
   │  ├─ LineChart.h/.cpp          themed QPainter line chart (no Qt Charts dependency)
   │  └─ StatsBar.h/.cpp           CPU · MEM · LOAD · TASKS in the header; click → Performance tab
   │
   └─ activity/                    Activity tab
      └─ ActivityTab.h/.cpp        table of audit.log + filters, updates live
```

## License
MIT — see [LICENSE](LICENSE).
