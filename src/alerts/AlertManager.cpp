#include "alerts/AlertManager.h"
#include "processes/AppGrouper.h"

#include <QHash>

namespace {

bool matches(const AlertRule &rule, const ProcessTarget &target) {
    if (!target.isValid()) {
        return false;
    }
    if (target.isGroup()) {
        return rule.target == AlertRule::Target::App && rule.appKey == target.appKey;
    }
    const ProcessInfo &p = target.processes.first();
    return rule.target == AlertRule::Target::Process &&
           rule.pid == p.pid && rule.startTime == p.startTime;
}

} // namespace

AlertManager &AlertManager::instance() {
    static AlertManager manager;
    return manager;
}

int AlertManager::addRule(AlertRule rule) {
    rule.id = nextId_++;
    rule.secondsAbove = 0;
    rule.fired = false;
    rules_.append(rule);
    emit ruleAdded(rule.id);
    return rule.id;
}

void AlertManager::removeRule(int id) {
    for (int i = 0; i < rules_.size(); ++i) {
        if (rules_[i].id == id) {
            rules_.removeAt(i);
            emit ruleRemoved(id);
            return;
        }
    }
}

QVector<AlertRule> AlertManager::rulesFor(const ProcessTarget &target) const {
    QVector<AlertRule> result;
    for (const AlertRule &rule : rules_) {
        if (matches(rule, target)) {
            result.append(rule);
        }
    }
    return result;
}

void AlertManager::onProcessesUpdated(const QVector<ProcessInfo> &snapshot) {
    if (rules_.isEmpty()) {
        return;
    }

    // Build lookups once per tick.
    QHash<int, const ProcessInfo *> byPid;
    for (const ProcessInfo &p : snapshot) {
        byPid.insert(p.pid, &p);
    }
    QHash<QString, AppGroup> byApp;
    for (const AlertRule &rule : rules_) {
        if (rule.target == AlertRule::Target::App) {
            for (const AppGroup &g : groupByApp(snapshot)) {
                byApp.insert(g.key, g);
            }
            break;
        }
    }

    auto currentValue = [&](const AlertRule &rule) -> std::optional<double> {
        const bool cpu = rule.metric == AlertRule::Metric::Cpu;
        if (rule.target == AlertRule::Target::Process) {
            const ProcessInfo *p = byPid.value(rule.pid, nullptr);
            if (!p || p->startTime != rule.startTime) {
                return std::nullopt;                    // exited (or PID reused)
            }
            return cpu ? p->cpu : double(p->mem);
        }
        auto it = byApp.constFind(rule.appKey);
        if (it == byApp.constEnd()) {
            return std::nullopt;                        // app closed
        }
        return cpu ? it->cpu : double(it->mem);
    };

    QVector<int> gone;
    for (AlertRule &rule : rules_) {
        if (const auto value = currentValue(rule)) {
            evaluate(rule, *value);
        } else {
            gone.append(rule.id);
        }
    }
    for (int id : gone) {
        removeRule(id);                                 // silent: only the UI updates
    }
}

void AlertManager::evaluate(AlertRule &rule, double value) {
    if (!rule.fired) {
        if (value > rule.threshold) {
            if (++rule.secondsAbove >= rule.sustainSec) {
                rule.fired = true;                      // notify once per episode
                emit alertTriggered(rule, value);
            }
        } else {
            rule.secondsAbove = 0;                      // spike ended
        }
    } else if (value < rule.threshold * kRearmRatio) {
        rule.fired = false;                             // clearly back to normal: re-arm
        rule.secondsAbove = 0;
    }
}
