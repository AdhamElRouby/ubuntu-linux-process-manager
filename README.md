# LPM — Linux Process Manager

C++17 / Qt 6 desktop app.

## 1. Install (Ubuntu)
```bash
sudo apt install build-essential cmake qt6-base-dev
```

## 2. Build
```bash
cmake -S . -B build
cmake --build build
```

## 3. Run
```bash
./build/lpm
```

**Shortcut:** `make` (build) · `make run` (build + run) · `make clean`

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
   │  ├─ PerformanceTab.h/.cpp   graphs layout
   │  ├─ SystemStats.h/.cpp      reads /proc/stat, meminfo, diskstats, net/dev (planned)
   │  └─ StatsBar.h/.cpp         small bar on top of the window (planned)
   │
   └─ activity/                  Activity tab                             C
      └─ ActivityTab.h/.cpp      table of audit.log + filters
```

### Rules
- Work **only in your folder**; touch `shared/` or `MainWindow` only after telling the team.
- One class per `.h/.cpp` pair, same name as the class.
- Add every new file to `add_executable(...)` in `CMakeLists.txt`.
- Owners: **A** = processes, main window · **B** = control · **C** = performance, activity, audit log.

## License
MIT — see [LICENSE](LICENSE).
