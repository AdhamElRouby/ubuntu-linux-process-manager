# Proctor tests

Everything here builds separately from the app, so `make`, `make run` and CI are unchanged.
All commands run on Ubuntu 24.04 from the repository root.

```bash
sudo apt install build-essential cmake qt6-base-dev          # same as the app
sudo apt install xvfb xdotool imagemagick                     # only for the stress / overhead runs
cmake -S tests -B build-tests && cmake --build build-tests -j
```

## 1. Unit and integration tests (Qt Test)

```bash
cd build-tests && QT_QPA_PLATFORM=offscreen ctest --output-on-failure
```

| Test program | What it checks |
|---|---|
| `test_procreader` | `/proc` reading matches the kernel: own process, process count, CPU % of a busy child, names with spaces / `)` / Unicode / over 15 bytes, 100 KB command lines, zombie and stopped states, reading while thousands of processes start and exit |
| `test_grouping` | Grouping by cgroup (services, apps, kernel threads, WSL trees), display names, PID tree, broken parents and parent loops, a 3,000-deep chain, search by name / user / exact PID |
| `test_safety` | What the safety policy blocks (PID ≤ 0, PID 1, Proctor itself, zombies) and what it only warns about (D/T states, services, shells, sshd, desktop) |
| `test_actions` | Signals, pause/resume and nice on real child processes; refusals for stale start time, wrong name, PID 1, self, unsupported signals, missing and other users' processes; a pidfd held across exit; the Stop workflow (graceful, escalation, declined, groups, busy) |
| `test_alerts` | Alert rules: 5-second sustain, one notification per episode, re-arm below 90 %, removal on exit or PID reuse, app totals, memory rules, notification text |
| `test_auditlog` | Audit log lines, private permissions, broken-line parser, 5 MB rotation, write failures, 8 threads writing at once; Activity tab display, filters, corrupt lines, rotation, 24-hour default, 10,000-entry cap |
| `test_systemstats` | Core count, ranges, memory and load against `/proc`, busy process in the top list, disk writes seen, 60-sample history, formatting |
| `test_monitor` | Snapshots arrive on the UI thread at the set interval; the scanner thread stops quickly |

**Root-only check (forced PID reuse).** As root, `test_actions` also makes the kernel give a dead
process's PID to a new process (`/proc/sys/kernel/ns_last_pid`) and checks that Proctor refuses
the stale snapshot and that a pidfd opened before the reuse cannot reach the new process:

```bash
sudo env HOME=$(mktemp -d) QT_QPA_PLATFORM=offscreen ./build-tests/test_actions
```

## 2. GUI walkthrough (manual test cases, automated)

Drives the real main window, control windows and dialogs, checks every result against `/proc`,
and saves a screenshot per step plus `gui-walkthrough.md`:

```bash
HOME=$(mktemp -d) QT_QPA_PLATFORM=offscreen ./build-tests/proctor_gui_walkthrough tests/results/screenshots
```

## 3. Benchmark: refresh latency

```bash
QT_QPA_PLATFORM=offscreen ./build-tests/proctor_bench 40
```

Times each step of one refresh (read `/proc`, system stats, grouping, trees, search) and the UI
update of the list view, the graph view and the Performance tab. Run it next to
`./build-tests/spawn_many 5000 &` to measure with more processes.

## 4. Overhead and stress runs (real window, virtual display)

```bash
make build
tests/stress/run_stress.sh ./build/Proctor ./build-tests tests/results overhead   # CPU / memory per view and load (or overhead-idle / overhead-load)
tests/stress/run_stress.sh ./build/Proctor ./build-tests tests/results stress     # churn, deep chain, zombies, CPU, memory, big log
tests/stress/run_stress.sh ./build/Proctor ./build-tests tests/results startup    # five start-ups: time until the window shows
```

Helpers: `spawn_many N` (N sleeping processes), `fork_chain DEPTH` (one very deep process tree),
`make_zombies N` (N zombies).

## Results

`results/` holds the outputs used in the report: `overhead.csv`, `stress.csv`, `bench-*.txt`,
`unit-tests.txt`, `gui-walkthrough.md` and the screenshots.
