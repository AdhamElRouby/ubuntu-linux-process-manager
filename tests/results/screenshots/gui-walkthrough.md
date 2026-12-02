# GUI walkthrough results

20 of 20 steps passed.

| ID | Test | Expected | Observed | Result | Screenshot |
|---|---|---|---|---|---|
| G01 | Processes tab, list by app | Live processes grouped by app, stats bar filled | 49 processes  ·  127 threads  ·  updates every second | PASS | 01-processes-list-by-app.png |
| G02 | Processes tab, graph view | Tree drawn around "This computer" | graph view shown | PASS | 02-processes-graph.png |
| G03 | Search in the PPID tree | Only demo-worker and its parent chain remain | 8 of 49 processes match “demo-worker” | PASS | 03-search-by-process.png |
| G10 | Open the control window | Details of demo-worker, all buttons enabled | Stop enabled: yes | PASS | 10-control-window.png |
| G11 | Pause | SIGSTOP accepted, state T | Process action / Signal 19 was accepted for PID 1049450. / / -> state T | PASS | 11-pause-result.png |
| G12 | Resume | SIGCONT accepted, state S | Process action / Signal 18 was accepted for PID 1049450. / / -> state S | PASS | 12-resume-result.png |
| G13 | Raise nice to 10 | Accepted, nice is 10 | Process action / Nice value for PID 1049450 is now 10. / / -> nice 10 | PASS | 13-renice-allowed.png |
| G14 | Lower nice back to 0 as a normal user | Refused by the kernel, error shown | Process action failed / Changing the nice value failed: Permission denied / / | PASS | 14-renice-denied.png |
| G15 | Stop a process that exits on SIGTERM | Preview, then "Process exited after SIGTERM" | Stop results / PID 1049451 (polite-job): Process exited after SIGTERM / / | PASS | 15-stop-preview.png, 16-stop-result.png |
| G16 | Stop a process that ignores SIGTERM | Asks before SIGKILL, then kills it | Process still running / These original processes are still running after SIGTERM. Send SIGKILL? / / stubborn-job (PID 1049452) -> Stop results / PID 1049452 (stubborn-job): SIGTERM accepted; process remains running after timeout; awaiting escalation choice PID 1049452 (stubborn-j | PASS | 17-stop-stubborn-preview.png, 18-escalation-prompt.png, 19-escalation-result.png |
| G17 | Force kill PID 1 | Blocked before any signal is sent | Process action failed / Blocked: Actions on PID 1 are blocked by LPM. / / | PASS | 20-pid1-blocked.png |
| G18 | Signal a root-owned process (SessionLeader) | Refused by the kernel (EPERM), error shown | Process action failed / Sending the signal failed: Operation not permitted / / | PASS | 21-root-process-denied.png |
| G19 | Control window for a zombie | State Z shown; Stop and Kill disabled | state shown: yes, Stop enabled: no | PASS | 22-zombie-control.png |
| G20 | Control window for a whole app | Member table listed; only Stop applies to a group | 13 members, Pause enabled: no | PASS | 23-group-control.png |
| G26 | Command line containing HTML ("<b>Owner: root</b>") | Shown as plain text, not as formatting | shown as plain text | PASS | 30-command-line-as-text.png |
| G21 | CPU alert at 2.1 % on a busy single-threaded process | Notification after 5 s above the threshold, logged as "alert" | Proctor alert / Proctor alert: cpu-burner (PID 1049453) / CPU 4.5 % > 2.1 % for 5 s / | PASS | 24-alert-rules.png, 25-alert-notification.png |
| G22 | CPU alert at the default 80 % | Never fires: one busy thread is only 4.2 % of this 24-core machine | alert entries in the log: 1 (only the first rule fired) | PASS | 24-alert-rules.png |
| G23 | Activity tab after the walkthrough | Every action and alert listed, newest first | 12 entries | PASS | 26-activity-tab.png |
| G24 | Performance tab (total and per core) | Live graphs with history, top consumers | graphs shown | PASS | 27-performance.png, 28-performance-per-core.png |
| G25 | Dark theme | Whole window switches theme | dark theme shown | PASS | 29-dark-mode.png |
