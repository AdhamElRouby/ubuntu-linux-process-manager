<p align="center">
  <img src="resources/lpm-logo.png" alt="Proctor logo" width="110">
</p>

<h1 align="center">Proctor</h1>

<p align="center">
  <b>A safe, app-aware process manager for Ubuntu</b>
</p>

<p align="center">
  <a href="https://github.com/AdhamElRouby/ubuntu-linux-process-manager/actions/workflows/build.yml"><img src="https://github.com/AdhamElRouby/ubuntu-linux-process-manager/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white" alt="C++17">
  <img src="https://img.shields.io/badge/Qt-6-41CD52?logo=qt&logoColor=white" alt="Qt 6">
  <img src="https://img.shields.io/badge/Ubuntu-24.04-E95420?logo=ubuntu&logoColor=white" alt="Ubuntu 24.04">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="MIT license"></a>
</p>

<p align="center">
  <img src="docs/images/01-main.png" alt="Proctor main window" width="820">
</p>

Proctor is a desktop process manager for Ubuntu. It shows your processes the way you think of them, as **apps** and **trees**, and makes every action safe by default: it checks the target, asks before anything destructive, and logs what it did.

## Features

- **Processes tab:** a live list or graph of every process, grouped **by app** (cgroups) or **by process** (parent/child tree), with search.
- **Control window:** double-click any process or app to see its details, change its priority, Stop, Force kill, Pause or Resume it, and set CPU or memory alerts.
- **Safe by default:** signals go through a `pidfd`, so a reused PID is never hit; PID 1 and Proctor itself are blocked; Stop sends `SIGTERM` first and asks before `SIGKILL`.
- **Performance tab:** 60 seconds of CPU (total or per core), memory and swap, disk and network, plus the top consumers.
- **Activity tab:** a filterable, live view of the audit log of every action and alert.
- **Light and dark theme**, and it runs as a normal user, with no root needed.

## Preview

| Graph view (by app) | Control window |
|:---:|:---:|
| <img src="docs/images/02-by-app-graph.png" alt="Graph view" width="420"> | <img src="docs/images/06-control-window.png" alt="Control window" width="300"> |
| **Performance** | **Activity** |
| <img src="docs/images/08-performance.png" alt="Performance tab" width="420"> | <img src="docs/images/09-activity.png" alt="Activity tab" width="420"> |

<p align="center">
  <img src="docs/images/10-dark-mode.png" alt="Dark mode" width="620"><br>
  <sub>Dark mode</sub>
</p>

## Getting started

**1. Install the dependencies (Ubuntu 24.04)**

```bash
sudo apt install build-essential cmake qt6-base-dev
```

**2. Build and run**

```bash
make run
```

`make build` only builds, and `make clean` removes the build folder.

## Architecture

<p align="center">
  <img src="docs/images/architecture.png" alt="Architecture diagram" width="760">
</p>

A worker thread (`ProcessScanner`) reads `/proc` every second and hands the snapshot to `ProcessMonitor` on the UI thread, which broadcasts it to the Processes tab, the Performance tab and the alerts. Every user action passes through one safety policy and one action layer before reaching the kernel, and every action and alert is appended to `~/.local/share/lpm/audit.log`, which the Activity tab reads.

## Project structure

```
lpm/
├─ CMakeLists.txt                  build config (add every new .cpp/.h here)
├─ Makefile                        shortcuts: make build | make run | make clean
├─ README.md
├─ docs/images/                   screenshots and diagrams used in this README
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
   │  ├─ ProcessScanner.h/.cpp     worker thread: runs ProcReader every 1 s
   │  ├─ ProcessMonitor.h/.cpp     owns the worker thread, re-emits processesUpdated on the UI thread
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
