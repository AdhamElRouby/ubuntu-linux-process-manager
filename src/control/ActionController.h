#pragma once

#include "ProcessActions.h"
#include "shared/ProcessTarget.h"

#include <QObject>
#include <QStringList>
#include <QTimer>

#include <memory>
#include <vector>

// coordinates the asynchronous TERM -> optional KILL workflow. It owns the
// pidfds for the whole wait, so escalation keeps targeting the same processes.
class ActionController final : public QObject {
    Q_OBJECT
public:
    explicit ActionController(QObject *parent = nullptr);

    bool isBusy() const;
    bool startStop(const ProcessTarget &target, int timeoutMs);
    void answerEscalation(bool sendKill);

signals:
    void statusChanged(const QString &message);
    void escalationRequired(const QString &targetList);
    void completed(const QString &summary);

private slots:
    void termTimeout();

private:
    struct Pending {
        std::unique_ptr<VerifiedProcess> process;
    };

    void finish();
    void record(const QString &action, const ProcessInfo &process, const QString &result);

    QTimer timer_;
    std::vector<Pending> waiting_;
    QStringList results_;
    QStringList auditWarnings_;
    bool awaitingAnswer_ = false;
};
