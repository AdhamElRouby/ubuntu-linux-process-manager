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
Files marked *(planned)* don't exist yet — create them in that place.

```
lpm/
├─ CMakeLists.txt                build config (add every new .cpp/.h here)
├─ README.md
└─ src/
   ├─ main.cpp                   app entry point                          A
   ├─ MainWindow.h/.cpp          main window + the 3 tabs                 A
   │
   ├─ shared/                    used by everyone — change only after team agrees
   │  ├─ ProcessInfo.h           struct with one process's data
   │  └─ AuditLog.h/.cpp         auditWrite(...) → audit.log            C
   │
   ├─ processes/                 Processes tab                            A
   │  ├─ ProcessesTab.h/.cpp     tab layout: toggles, search, views
   │  ├─ ProcReader.h/.cpp       reads /proc → QVector<ProcessInfo> (planned)
   │  ├─ CgroupReader.h/.cpp     groups processes into apps (planned)
   │  ├─ ProcessListView.h/.cpp  list view (QTreeView) (planned)
   │  └─ ProcessGraphView.h/.cpp graph view (QGraphicsView) (planned)
   │
   ├─ control/                   Control window + actions + safety        B
   │  ├─ ControlWindow.h/.cpp    details, nice, buttons (planned)
   │  ├─ Actions.h/.cpp          kill, pidfd, setpriority, TERM→KILL (planned)
   │  ├─ Safety.h/.cpp           protected/blocked lists, PID-reuse, service check (planned)
   │  ├─ SafetyDialogs.h/.cpp    preview / confirm / blocked / elevation (planned)
   │  └─ Alerts.h/.cpp           thresholds → notification (planned)
   │
   ├─ performance/               Performance tab + top stats bar          C
   │  ├─ PerformanceTab.h/.cpp   CPU / memory / disk / network cards + top consumers
   │  ├─ SystemStats.h/.cpp      reads /proc/stat, meminfo, loadavg, diskstats, net/dev; 60 s history
   │  ├─ LineChart.h/.cpp        themed QPainter line chart (no Qt Charts dependency)
   │  └─ StatsBar.h/.cpp         CPU · MEM · LOAD · TASKS in the header; click → Performance tab
   │
   └─ activity/                  Activity tab                             C
      └─ ActivityTab.h/.cpp      table of audit.log + filters, updates live
```

## License
MIT — see [LICENSE](LICENSE).
