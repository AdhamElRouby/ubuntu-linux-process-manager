#pragma once
#include "alerts/AlertRule.h"
#include "shared/ProcessInfo.h"
#include "shared/ProcessTarget.h"

#include <QObject>
#include <QVector>
#include <optional>

// Holds all alert rules and checks them against every process snapshot.
// One instance for the whole app; MainWindow feeds it processesUpdated.
class AlertManager : public QObject {
    Q_OBJECT
public:
    static AlertManager &instance();

    // Value must stay above the threshold this long before an alert fires.
    static constexpr int kSustainSec = 5;
    // Re-arm once the value drops below this fraction of the threshold.
    static constexpr double kRearmRatio = 0.9;

    int addRule(AlertRule rule);            // returns the new id
    void removeRule(int id);
    QVector<AlertRule> rulesFor(const ProcessTarget &target) const;

public slots:
    void onProcessesUpdated(const QVector<ProcessInfo> &snapshot);

signals:
    void alertTriggered(const AlertRule &rule, double value);
    void ruleAdded(int id);
    void ruleRemoved(int id);               // manual remove or target exited

private:
    AlertManager() = default;
    void evaluate(AlertRule &rule, double value);

    QVector<AlertRule> rules_;
    int nextId_ = 1;
};
