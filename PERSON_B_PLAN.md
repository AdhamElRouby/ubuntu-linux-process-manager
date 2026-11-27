# Person B Implementation Plan

This plan divides Person B's work into four phases. The research outline is
context, not a binding specification. When requirements are ambiguous, the
implementation will use the assumptions documented below and the team will be
informed of them.

## Architectural direction

Person B's code should have three distinct layers:

```text
ControlWindow
     | user requests
     v
ActionController
     | validates and coordinates
     v
Linux process operations
     | kill(), setpriority(), pidfd...
     v
Linux kernel
```

The UI must not invoke `kill()` or `setpriority()` directly. Otherwise,
confirmation, validation, logging, timeouts, and error handling will become
duplicated across button callbacks.

The expected project-level data flow is:

```text
Person A supplies ProcessInfo
          |
          v
Person B displays target
          |
          v
User requests an action
          |
          v
Safety policy validates it
          |
          v
Action engine performs it
          |
          v
Person C's audit logger records the result
```

## Working assumptions to tell the team

These decisions allow Person B to proceed without waiting for a complete team
specification:

1. Person A passes a value-copy snapshot of the selected target to Person B.
   A target can contain either one process or an exact list of processes that
   represent an app.
2. The single-process/group distinction is explicit; it is not inferred only
   from the vector size.
3. An open control window initially shows its last snapshot. Live refreshes can
   later arrive through a Qt signal, but actions always revalidate the target
   independently.
4. Person B defines a small target type and informs the team before Person A
   connects the Processes tab to it.
5. Audit entries use stable action names agreed through code, initially:
   `signal`, `stop`, `force-kill`, `pause`, `resume`, and `renice`.
6. The existing `auditWrite()` function is used initially. Any signature change
   will be communicated to Person C first.
7. Normal-user operation is the required path. Privilege elevation is optional
   and will not block the core implementation.
8. Resource limits and cgroup modification are outside Person B's initial
   scope. Service detection is initially warning-only.
9. Alerts are optional until process actions, safety, and integration are
   reliable.

---

# Phase 1 - Control window and integration contract

## Purpose and relationship to the project

This phase creates the place where users inspect and control a process. It is
the bridge between Person A's process collection and every later action that
Person B implements.

The Processes tab tells the user that a process exists. The control window
answers:

- What is this process?
- Who owns it?
- What state is it in?
- How much CPU and memory is it using?
- What process or app group does it belong to?
- What actions are available for it?

At the end of this phase, the window displays real or fake process data but does
not modify processes. Establishing the UI and integration boundary before
adding destructive operations makes later work easier to test.

## Concepts to learn first

Only a focused Qt 6 refresher is required:

- `QObject`, `QWidget`, and `QDialog`
- Parent-based Qt object ownership
- Signals and slots
- `QVBoxLayout`, `QHBoxLayout`, and `QFormLayout`
- `QLabel`, `QPushButton`, `QComboBox`, `QSpinBox`, and `QSlider`
- Modal versus modeless windows
- The Qt event loop
- Why blocking work must not run in a button callback

Custom painting, QML, advanced model/view programming, and threading are not
needed yet.

## Requirements

### 1. Define the target passed by Person A

An empty vector, one-process vector, and app vector have implicit meanings. A
small explicit type is clearer:

```cpp
struct ProcessTarget {
    QString displayName;
    QVector<ProcessInfo> processes;
    bool representsGroup = false;
};
```

The final name can change, but these semantics should remain:

- The target is passed by value as a snapshot.
- One process and one app group are unambiguous.
- An empty process list is invalid.
- A group contains an exact member list rather than a name pattern.
- Later live updates may replace displayed metrics but must not silently change
  the identity of an action target.
- The first version may open multiple control windows; deduplicating them is
  optional.

### 2. Create the control module

Initial files:

```text
src/control/
|-- ControlWindow.h
`-- ControlWindow.cpp
```

Use a modeless `QDialog`. It behaves like a details window without blocking the
rest of LPM.

### 3. Display process information

For a single process, show at least:

- Name
- PID and PPID
- Owner
- State with a human-readable explanation
- CPU percentage
- Resident memory
- Nice value
- Command line
- Cgroup
- Start information when it can be calculated correctly

For a group, show:

- App/group name
- Number of processes
- Aggregate CPU usage
- Aggregate resident memory
- Member processes
- Whether an action applies to one process or the entire group

`ProcessInfo::startTime` is clock ticks since boot, not a wall-clock timestamp.
Displaying a date or age requires `_SC_CLK_TCK` and the system boot time. Until
that conversion is implemented, label it as raw start ticks or omit it from the
UI.

### 4. Prepare action controls

Add controls for:

- Stop
- Force kill
- Pause
- Resume
- Send signal
- Nice value and Apply

During Phase 1 these controls should be disabled or produce an explicit
development message. They must not silently do nothing, and no real process
action should be executed yet.

### 5. Represent a stale target

The window must support a "process no longer exists" state:

- Destructive controls become disabled.
- Last-known information may remain visible.
- The UI clearly says the process exited.
- A new process with the same PID is not treated as the original target.

### 6. Keep presentation separate from operations

`ControlWindow` may collect input and display results, but it must not eventually
contain direct calls such as:

```cpp
::kill(pid, SIGTERM);
```

It should submit higher-level requests to the action layer introduced in Phase
2.

## Completion criteria

- Person A can open the window with one `ProcessInfo`.
- The window displays all currently available fields correctly.
- A group can be represented without ambiguity.
- Action controls exist without performing unsafe operations.
- Fake data can be replaced by real data without redesigning the UI.
- Closing the window does not terminate LPM or leave invalid callbacks.
- The project builds cleanly.

---

# Phase 2 - Single-process action engine

## Purpose and relationship to the project

This phase implements the Linux mechanisms for controlling one process. It
intentionally excludes bulk actions, automatic TERM-to-KILL escalation,
privilege elevation, and detailed systemd behavior.

Every higher-level feature eventually relies on a small set of primitives:

- Send a signal.
- Change a process's nice value.
- Determine whether a target still exists.
- Verify that a PID still identifies the expected process.

These primitives must be correct before safety dialogs and group workflows are
built around them.

## Concepts and tools to learn first

- POSIX/Linux signals
- `kill(2)`, its return value, and `errno`
- `setpriority(2)` and nice values
- Process ownership and signal permissions
- PID reuse
- `/proc/<pid>/stat`, especially the start-time field
- `pidfd_open(2)` and `pidfd_send_signal(2)` conceptually
- RAII for Linux file descriptors in C++
- Translating `errno` into useful UI messages

Useful local manuals:

```bash
man 2 kill
man 2 setpriority
man 2 getpriority
man 2 pidfd_open
man 2 pidfd_send_signal
man 5 proc_pid_stat
man 7 signal
```

## Requirements

### 1. Create an OS action layer

Add files such as:

```text
src/control/
|-- ProcessActions.h
`-- ProcessActions.cpp
```

Return structured results rather than plain booleans:

```cpp
struct ActionResult {
    bool success = false;
    int errorNumber = 0;
    QString message;
};
```

Likely operations include:

```cpp
ActionResult sendSignal(const ProcessIdentity &target, int signal);
ActionResult changeNice(const ProcessIdentity &target, int niceValue);
bool processStillMatches(const ProcessIdentity &target);
```

### 2. Represent process identity safely

A PID is not a permanent identity because Linux reuses PIDs. At minimum:

```cpp
struct ProcessIdentity {
    int pid = 0;
    quint64 startTime = 0;
    QString name;
};
```

Preferred behavior:

1. Open a pidfd for the target.
2. Use the pidfd for supported signal actions.
3. If pidfd support is unavailable, compare PID and start time immediately
   before the action.
4. Reject the request if the process vanished or the identity changed.

A start-time comparison reduces PID-reuse risk but leaves a small
time-of-check/time-of-use window. A pidfd is the stronger mechanism.

### 3. Implement signal sending

Initial supported signals:

- `SIGTERM`
- `SIGKILL`
- `SIGSTOP`
- `SIGCONT`
- `SIGHUP`

Validate all input. The UI must never pass PID `0`, `-1`, or negative
process-group semantics to `kill()`.

Distinguish at least:

- Success: the kernel accepted the signal.
- `ESRCH`: target no longer exists or cannot be found under that identity.
- `EPERM`: insufficient permission.
- `EINVAL`: invalid signal.
- Other failures.

Successful signal delivery does not prove that a process exited. `SIGTERM` may
be handled or ignored, and `SIGKILL` cannot finish a task stuck in
uninterruptible kernel sleep until the kernel operation returns.

### 4. Implement nice changes

- Validate the range `-20` through `19`.
- Increasing the numeric nice value lowers scheduling priority.
- Normal users can generally lower the priority of processes they own.
- Raising priority commonly requires privilege.
- Report `setpriority()` failures through `errno`.
- Reread the nice value after the operation instead of assuming it changed.

Use numeric transitions in the UI, for example `nice 0 -> 10`, because phrases
such as "increase priority" are ambiguous.

### 5. Connect the action engine to the UI

Each button flow should:

1. Capture the request.
2. Validate the target identity.
3. Call the action layer.
4. Display the structured result.
5. Refresh shown process data when possible.
6. Write an audit record.

A simple confirmation before `SIGKILL` is acceptable here; the complete safety
policy belongs to Phase 3.

### 6. Integrate the audit logger

Record:

- Requested action
- PID and last-known name
- Whether the request was accepted
- The actual failure reason when rejected

Do not record a zero return from `kill()` as "process exited". It only confirms
that the signal request was accepted.

The existing logger silently returns when the file cannot be opened. Changing
it to return a logging result may be useful, but that interface change must be
communicated to Person C.

## Testing requirements

Use disposable processes started specifically for testing, such as:

```bash
sleep 300
```

Test:

- Pause with `SIGSTOP` and verify the stopped state.
- Resume with `SIGCONT`.
- Change nice from `0` to a larger number.
- Send `SIGTERM`.
- Attempt an action after the process exits.
- Attempt an action on a process not owned by the current user.
- Attempt an invalid nice change.

Do not test destructive behavior against PID 1, the desktop session, SSH, or
arbitrary existing processes.

## Completion criteria

- Single-process signals work.
- Nice changes work within normal-user permissions.
- PID identity is checked.
- Errors are precise and visible.
- The UI stays responsive.
- Every attempted action is audited.
- Tests use controlled disposable processes.

---

# Phase 3 - Safety policy and graceful workflows

## Purpose and relationship to the project

This phase turns primitive actions into safe user workflows. Its central feature
is a Stop operation:

1. Validate the target.
2. Preview exactly what will be affected.
3. Send `SIGTERM`.
4. Wait without blocking the GUI.
5. Check whether the same process exited.
6. Offer or perform `SIGKILL` only if it remains alive.

Without this phase, LPM is mostly a graphical wrapper around `kill` and
`renice`. The safety workflow is a main proposed distinction from basic process
managers.

## Concepts to learn first

- `SIGTERM` versus `SIGKILL`
- Qt's event loop and `QTimer`
- Asynchronous state machines
- Race conditions and stale process data
- Partial success in bulk operations
- Process groups, cgroups, and UI-defined app groups
- Time-of-check/time-of-use limitations

## Requirements

### 1. Add policy and coordination layers

Suggested files:

```text
src/control/
|-- SafetyPolicy.h
|-- SafetyPolicy.cpp
|-- ActionController.h
`-- ActionController.cpp
```

`SafetyPolicy` classifies requests but does not execute them. A possible result
classification is:

```cpp
enum class SafetyDecision {
    Allowed,
    ConfirmationRequired,
    Blocked,
    TargetGone,
    IdentityChanged
};
```

Each decision must carry a reason suitable for display.

### 2. Define blocked and protected targets

Initial policy:

- Block PIDs less than or equal to zero.
- Block actions targeting LPM itself.
- Block signals to PID 1 as an LPM policy.
- Require strong confirmation for the user's shell and desktop/session-critical
  processes.
- Warn for `sshd`, especially when LPM is running inside an SSH session.
- Disable meaningless direct actions on zombies.
- Explain that `D`-state processes may not respond immediately.

Do not rely only on process names for protection. Names may collide or change.
Use PID, ownership, cgroup/session context, and known relationships when
available.

"Block all kernel threads" is not treated as a security guarantee. Detection
from an empty command line is heuristic, and normal users usually lack
permission to signal kernel threads. They may be shown as read-only in the UI.

### 3. Add confirmation previews

Before destructive operations, show:

- Requested action
- Signal name and number
- Every PID and name in the target set
- Single-process versus app-group scope
- Targets that already disappeared
- Protected targets requiring stronger confirmation
- Stop timeout and escalation behavior

A group dialog must allow inspection of the actual member list rather than only
showing a count.

### 4. Implement non-blocking graceful stop

Do not call `sleep()` in the GUI thread. Use `ActionController` and `QTimer`:

1. Revalidate the target.
2. Send `SIGTERM`.
3. Start a timer.
4. Keep the application responsive.
5. At timeout, check the original identity.
6. If it exited, report graceful completion.
7. If it remains, ask whether to escalate or follow the explicit selected
   policy.
8. If the PID now identifies a different process, never signal it.

The initial implementation should prompt before escalation. Automatically
turning every Stop into a future `SIGKILL` is more destructive than the label
"Stop" suggests.

### 5. Implement group actions with per-target results

- Freeze the exact preview list when the user confirms.
- Retain PID and start time for every member.
- Revalidate each member independently.
- Record success or failure per member.
- Produce an aggregate summary.
- Do not make the whole action fail because one member exited.
- Do not discover and silently add new matching processes during execution.

Sequential execution is sufficient initially and is easier to reason about than
concurrent signaling.

Example result:

```text
SIGTERM requested for 8 processes:
6 accepted
1 already exited
1 permission denied
```

### 6. Explain relevant process states

- Zombie: it has already exited; its parent must reap it.
- `D` state: a signal may remain pending until the kernel operation returns.
- Stopped process: signal behavior may require special explanation or a resume.
- Service-managed process: the service manager may restart it.

The UI must not describe these cases as generic unexplained action failures.

### 7. Add limited service awareness

First version:

- Detect unit-looking cgroup components such as `*.service`.
- Warn that the process appears to belong to a managed service.
- Explain that it may be restarted.
- Do not claim to know its `Restart=` policy unless that property was actually
  queried successfully.

Systemd D-Bus integration and a "Stop service" operation are extensions, not
requirements for the first safe implementation.

## Completion criteria

- Destructive actions always show a target preview.
- Stop uses `SIGTERM` followed by an asynchronous timeout.
- Escalation cannot target a reused PID.
- PID 1, invalid targets, and LPM itself are blocked.
- Protected targets receive meaningful warnings.
- Group actions produce per-process results.
- Zombie and `D`-state behavior is explained accurately.
- No action or timer blocks the Qt event loop.

---

# Phase 4 - Integration, hardening, and selected extensions

## Purpose and relationship to the project

This phase turns Person B's isolated implementation into a dependable component
of the complete LPM. It prioritizes live integration and failure handling before
optional features.

A feature that works only with fake data is not complete. This phase connects
Person A's live snapshots, Person C's audit display, and realistic process
failure conditions.

## Concepts to learn first

- Cross-module Qt signal/slot connections
- Object ownership and callback lifetimes
- Unit tests versus integration tests
- Permission-related failure paths
- Controlled subprocesses used as test fixtures
- Required functionality versus demonstration polish

## Requirements

### 1. Integrate with Person A

Verify that:

- Double-clicking a real process opens the correct target.
- Live metric updates do not replace the target identity.
- Main-tab search and filtering do not invalidate open windows.
- Group selection passes an exact member list.
- Process exit while a window is open is handled safely.
- CPU and memory can update without rebuilding the entire window.

### 2. Integrate with Person C

Verify that:

- Every attempted action creates a consistent audit entry.
- The Activity tab can parse all result values.
- Action names use the agreed vocabulary.
- Partial group results have a representable format.
- Failed and denied operations are distinguishable.
- Timestamps and usernames are handled consistently.

### 3. Test failure paths

At minimum:

- Target exits before confirmation.
- Target exits during the TERM timeout.
- Target is already stopped.
- Permission is denied.
- Nice value is outside the accepted range.
- A group contains both existing and exited members.
- The audit log cannot be opened.
- `/proc` data temporarily cannot be read.
- A control window closes while a timer is active.
- The main window closes while child windows exist.

### 4. Add at most one optional extension initially

Recommended order:

1. Per-process CPU or memory alert
2. Arbitrary-signal dialog
3. Better service warning
4. Group alert
5. Privilege elevation

Privilege elevation should be last. A trustworthy design usually needs a small
privileged helper or polkit-authorized service with a narrow interface. A
password dialog inside LPM does not grant Linux privileges, and sending broad
commands through `pkexec` creates additional security concerns.

Alerts overlap with Person A's collector: Person B can define alert rules, while
Person A's snapshots provide measurements. An in-application alert is an
acceptable first version if desktop notification integration costs too much
time.

### 5. Document and prepare the demonstration

Document:

- Supported signals
- Stop and timeout behavior
- Force-kill semantics
- Permission limitations
- Blocked and protected targets
- PID-reuse protection
- Known limitations

Prepare a repeatable demonstration using disposable test processes rather than
depending on arbitrary processes running during the presentation.

## Completion criteria

- The control window works with Person A's real data.
- Audit output works with Person C's Activity tab.
- Core workflows have controlled tests.
- Permission and process-exit failures are understandable.
- The UI never freezes during actions.
- The demonstration does not depend on root access.
- Optional features have not compromised core reliability.

---

# Scope decisions

These are implementation decisions rather than facts imposed by the professor:

- Use four phases.
- Normal-user operation is mandatory; elevation is optional.
- Establish single-process correctness before group actions.
- Use frozen, previewed lists for group actions.
- Do not enable automatic `SIGKILL` escalation without an explicit user choice.
- Require PID identity validation.
- Start with warning-only service awareness.
- Implement alerts only after safety and integration.
- Defer resource limits and cgroup modification.
- Keep syscalls out of `ControlWindow`.

