#include "SafetyPolicy.h"

#include <QSet>
#include <QStringList>

namespace {

SafetyFinding inspect(const ProcessInfo &process, int lpmPid, bool forceKill) {
    if (process.pid <= 0) {
        return {true, "The target has an invalid PID.", {}};
    }
    if (process.pid == 1) {
        return {true, "Actions on PID 1 are blocked by LPM.", {}};
    }
    if (process.pid == lpmPid) {
        return {true, "Actions on LPM itself are blocked.", {}};
    }
    if (process.state == 'Z' || process.state == 'X') {
        return {true, "This process has already exited.", {}};
    }

    QStringList warnings;
    if (process.state == 'D') {
        warnings << "The process is in uninterruptible sleep. A signal will remain pending until its kernel operation returns.";
    }
    if (process.state == 'T' || process.state == 't') {
        warnings << "The process is already stopped or tracing-stopped. SIGTERM will remain pending until it is continued.";
    }
    if (process.cgroup.contains(".service", Qt::CaseInsensitive)) {
        warnings << "The process appears to belong to a service cgroup and may be restarted by its manager.";
    }

    // this is just a list of process names I could think of. there might be other
    // processes that could be added to the list
    static const QSet<QString> sensitiveNames = {
        "bash", "zsh", "fish", "sshd", "gnome-shell", "plasmashell",
        "kwin_wayland", "kwin_x11", "Xorg", "Xwayland"
    };
    if (sensitiveNames.contains(process.name)) {
        warnings << QString("%1 may be important to your shell, remote session, or desktop. Verify the PID before continuing.").arg(process.name);
    }
    if (forceKill) {
        warnings << "SIGKILL cannot be caught and does not allow the process to clean up.";
    }

    return {false, {}, warnings.join('\n')};
}

} // namespace

SafetyFinding SafetyPolicy::inspectForStop(const ProcessInfo &process, int lpmPid) {
    return inspect(process, lpmPid, false);
}

SafetyFinding SafetyPolicy::inspectForForceKill(const ProcessInfo &process, int lpmPid) {
    return inspect(process, lpmPid, true);
}
