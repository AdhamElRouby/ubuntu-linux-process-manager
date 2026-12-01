#pragma once

#include "shared/ProcessTarget.h"

#include <QDialog>

class QLabel;
class QComboBox;
class QSpinBox;
class QTableWidget;
class QWidget;

// A control/details dialog for one process or one applicatoin group.
class ControlWindow final : public QDialog {
    Q_OBJECT

public:
    explicit ControlWindow(ProcessTarget target, QWidget *parent = nullptr);
    // Used primarily to update the window with a new snapshot
    void setTarget(ProcessTarget target);
    // Used to indicate to the user that the current process exits or
    // the current application group has no remaining members (or also invalid)
    void markTargetExited();
private:
    void buildUi();
    void renderTarget();
    void setActionsEnabled(bool enabled);

    static QString stateDescription(char state);
    static QString formatBytes(qint64 bytes);

    ProcessTarget target_;
    bool targetExited_ = false;

    QLabel *titleLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QLabel *scopeValue_ = nullptr;
    QLabel *nameValue_ = nullptr;
    QLabel *pidValue_ = nullptr;
    QLabel *ppidValue_ = nullptr;
    QLabel *ownerValue_ = nullptr;
    QLabel *stateValue_ = nullptr;
    QLabel *cpuValue_ = nullptr;
    QLabel *memoryValue_ = nullptr;
    QLabel *niceValue_ = nullptr;
    QLabel *commandValue_ = nullptr;
    QLabel *cgroupValue_ = nullptr;
    QLabel *startTimeValue_ = nullptr;

    QTableWidget *membersTable_ = nullptr;
    QSpinBox *niceSpin_ = nullptr;
    QComboBox *signalCombo_ = nullptr;
    QPushButton *applyNiceButton_ = nullptr;
    QPushButton *stopButton_ = nullptr;
    QPushButton *forceKillButton_ = nullptr;
    QPushButton *pauseButton_ = nullptr;
    QPushButton *resumeButton_ = nullptr;
    QPushButton *sendSignalButton_ = nullptr;
};