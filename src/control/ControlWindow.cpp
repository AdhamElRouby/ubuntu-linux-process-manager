#include "ControlWindow.h"
#include "ActionController.h"
#include "SignalCatalog.h"
#include "ProcessActions.h"
#include "SafetyPolicy.h"
#include "shared/AuditLog.h"
#include "alerts/AlertManager.h"

#include <QMessageBox>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QListWidget>
#include <QFormLayout>
#include <QFont>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <csignal>
#include <unistd.h>
#include <utility>

namespace {

const QSize kDefaultControlWindowSize{760, 760};
constexpr double kBytesPerMiB = 1024.0 * 1024.0;
const int kMinNiceValue = -20, kMaxNiceValue = 19;
const int kStopTimeoutMs = 3000;

// Process names and command lines are chosen by the process itself: never let Qt
// interpret them as HTML (a command line could otherwise fake lines in the window).
void showPlain(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text) {
    QMessageBox box(icon, title, text, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

QString targetPreview(const ProcessTarget &target, int lpmPid, bool forceKill) {
    QStringList lines;
    for (const ProcessInfo &process : target.processes) {
        const SafetyFinding finding = forceKill
            ? SafetyPolicy::inspectForForceKill(process, lpmPid)
            : SafetyPolicy::inspectForStop(process, lpmPid);
        QString line = QString("%1 (PID %2)").arg(process.name).arg(process.pid);
        if (finding.blocked) {
            line += " — BLOCKED: " + finding.reason;
        } else {
            if (!finding.warning.isEmpty()) {
                line += " — WARNING: " + finding.warning;
            }
            QString identityError;
            if (!ProcessActions::openVerified(process, &identityError)) {
                line += " — NOT VERIFIED: " + identityError;
            }
        }
        lines << line;
    }
    return lines.join('\n');
}

} // namespace

ControlWindow::ControlWindow(ProcessTarget target, QWidget * parent) 
    : QDialog(parent), target_(std::move(target)) {
    
    // Modeless: it keeps the user able to use the main LPM window
    setModal(false);
    resize(kDefaultControlWindowSize);

    actionController_ = new ActionController(this);
    buildUi();

    connect(actionController_, &ActionController::statusChanged,
            statusLabel_, &QLabel::setText);
    connect(actionController_, &ActionController::completed, this,
            [this](const QString &summary) {
                statusLabel_->setText("Stop workflow complete.");
                showPlain(this, QMessageBox::Information, "Stop results", summary);
                setActionsEnabled(target_.isValid() && !targetExited_);
            });
    connect(actionController_, &ActionController::escalationRequired, this,
            [this](const QString &targetsStillRunning) {
                QMessageBox box(QMessageBox::Warning, "Process still running",
                    "These original processes are still running after SIGTERM. Send SIGKILL?",
                    QMessageBox::Yes | QMessageBox::No, this);
                box.setDefaultButton(QMessageBox::No);
                box.setDetailedText(targetsStillRunning);
                actionController_->answerEscalation(box.exec() == QMessageBox::Yes);
            });

    renderTarget();
    refreshAlerts();
    connect(&AlertManager::instance(), &AlertManager::ruleAdded, this, &ControlWindow::refreshAlerts);
    connect(&AlertManager::instance(), &AlertManager::ruleRemoved, this, &ControlWindow::refreshAlerts);
}

void ControlWindow::buildUi() {
    auto *mainLayout = new QVBoxLayout(this);

    // Title
    titleLabel_ = new QLabel(this);
    // treat the title as plaintext. the default for QT is `AutoText` which might
    // interpret something like <worker> as HTML.
    titleLabel_->setTextFormat(Qt::PlainText);
    QFont titleFont = titleLabel_->font();
    // The app font is sized in pixels (Theme::loadFont), where pointSize() is -1.
    if (titleFont.pixelSize() > 0) {
        titleFont.setPixelSize(titleFont.pixelSize() + 5);
    } else {
        titleFont.setPointSize(titleFont.pointSize() + 3);
    }
    titleFont.setBold(true);
    titleLabel_->setFont(titleFont);
    mainLayout->addWidget(titleLabel_);

    // Status
    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    mainLayout->addWidget(statusLabel_);

    // Details (First Group)
    auto *detailsGroup = new QGroupBox("Target details", this);
    auto *detailsLayout = new QFormLayout(detailsGroup);

    scopeValue_ = new QLabel(detailsGroup);
    nameValue_ = new QLabel(detailsGroup);
    pidValue_ = new QLabel(detailsGroup);
    ppidValue_ = new QLabel(detailsGroup);
    ownerValue_ = new QLabel(detailsGroup);
    stateValue_ = new QLabel(detailsGroup);
    cpuValue_ = new QLabel(detailsGroup);
    memoryValue_ = new QLabel(detailsGroup);
    niceValue_ = new QLabel(detailsGroup);
    commandValue_ = new QLabel(detailsGroup);
    cgroupValue_ = new QLabel(detailsGroup);
    startTimeValue_ = new QLabel(detailsGroup);
    // Like the title: the values come from the process, so show them as plain text.
    for (QLabel *value : {scopeValue_, nameValue_, pidValue_, ppidValue_, ownerValue_, stateValue_, cpuValue_,
                          memoryValue_, niceValue_, commandValue_, cgroupValue_, startTimeValue_}) {
        value->setTextFormat(Qt::PlainText);
    }

    // Commands and Cgroup paths can be long, so we allow them to wrap
    commandValue_->setWordWrap(true);
    cgroupValue_->setWordWrap(true);
    commandValue_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    cgroupValue_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    detailsLayout->addRow("Scope:", scopeValue_);
    detailsLayout->addRow("Name:", nameValue_);
    detailsLayout->addRow("PID:", pidValue_);
    detailsLayout->addRow("Parent PID:", ppidValue_);
    detailsLayout->addRow("Owner:", ownerValue_);
    detailsLayout->addRow("State:", stateValue_);
    detailsLayout->addRow("CPU:", cpuValue_);
    detailsLayout->addRow("Resident memory:", memoryValue_);
    detailsLayout->addRow("Nice value:", niceValue_);
    detailsLayout->addRow("Command:", commandValue_);
    detailsLayout->addRow("Cgroup:", cgroupValue_);
    detailsLayout->addRow("Start ticks:", startTimeValue_);

    mainLayout->addWidget(detailsGroup);

    // Members (Second Group)
    auto *membersGroup = new QGroupBox("Group members", this);
    auto *membersLayout = new QVBoxLayout(membersGroup);

    membersTable_ = new QTableWidget(membersGroup);
    membersTable_->setMinimumHeight(160);
    membersTable_->setColumnCount(5);
    membersTable_->setHorizontalHeaderLabels({
        "PID", "Name", "CPU %", "Memory", "State"
    });
    // QTableWidget is editable by default (i.e., users can edit cell content). disable that
    membersTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // selection behaviour is "row" (individual cells is the default). we can only select at
    // most one row at a time
    membersTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    membersTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    // hide the vertical numbering header (PID is already there and it is more descriptive)
    membersTable_->verticalHeader()->setVisible(false);
    // Let the first comlumn (i.e, "Name") stretch to fill the what remains
    membersTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);

    membersLayout->addWidget(membersTable_);
    mainLayout->addWidget(membersGroup);

    // Controls (Third Group)
    auto *controlsGroup = new QGroupBox("Controls", this);
    auto *controlsLayout = new QVBoxLayout(controlsGroup);

    auto *niceRow = new QHBoxLayout;
    niceSpin_ = new QSpinBox(controlsGroup);
    niceSpin_->setRange(kMinNiceValue, kMaxNiceValue);
    applyNiceButton_ = new QPushButton("Apply nice value", controlsGroup);
    niceRow->addWidget(new QLabel("Nice: ", controlsGroup));
    niceRow->addWidget(niceSpin_);
    niceRow->addWidget(applyNiceButton_);
    niceRow->addStretch();
    controlsLayout->addLayout(niceRow);

    auto signalRow = new QHBoxLayout;
    signalCombo_ = new QComboBox(controlsGroup);
    for (const SignalDefinition &signal : supportedSignals()) {
        const QString label = QString("%1 (%2) — %3")
            .arg(signal.name).arg(signal.number).arg(signal.description);

        // store the actual signal number separately from the visible text.
        signalCombo_->addItem(label, signal.number);
    }
    sendSignalButton_ = new QPushButton("Send selected signal", controlsGroup);
    signalRow->addWidget(signalCombo_);
    signalRow->addWidget(sendSignalButton_);
    controlsLayout->addLayout(signalRow);

    auto actionRow = new QHBoxLayout;
    stopButton_ = new QPushButton("Stop", controlsGroup);
    forceKillButton_ = new QPushButton("Force kill", controlsGroup);
    pauseButton_ = new QPushButton("Pause", controlsGroup);
    resumeButton_ = new QPushButton("Resume", controlsGroup);
    actionRow->addWidget(stopButton_);
    actionRow->addWidget(forceKillButton_);
    actionRow->addWidget(pauseButton_);
    actionRow->addWidget(resumeButton_);
    actionRow->addStretch();
    controlsLayout->addLayout(actionRow);

    mainLayout->addWidget(controlsGroup);

    buildAlertsUi(this, mainLayout);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(buttons);

    connect(sendSignalButton_, &QPushButton::clicked,
        this, &ControlWindow::sendSelectedSignal);
    connect(stopButton_, &QPushButton::clicked,
            this, &ControlWindow::stopSelectedProcess);
    connect(forceKillButton_, &QPushButton::clicked,
            this, &ControlWindow::forceKillSelectedProcess);
    connect(pauseButton_, &QPushButton::clicked,
            this, &ControlWindow::pauseSelectedProcess);
    connect(resumeButton_, &QPushButton::clicked,
            this, &ControlWindow::resumeSelectedProcess);
    connect(applyNiceButton_, &QPushButton::clicked,
            this, &ControlWindow::applyNiceValue);

    setActionsEnabled(false);
}

void ControlWindow::setTarget(ProcessTarget target) {
    if (!target.isValid()) {
        markTargetExited();
        return;
    }

    target_ = std::move(target);
    targetExited_ = false;
    renderTarget();
}


void ControlWindow::markTargetExited() {
    targetExited_ = true;
    statusLabel_->setText(
        "This target is no longer running. The values below are the last "
        "known snapshot.");
    setActionsEnabled(false);
}

void ControlWindow::renderTarget() {
    if (!target_.isValid()) {
        setWindowTitle("Invalid process target - LPM");
        titleLabel_->setText("Invalid process target");
        statusLabel_->setText(
            "The control window received an empty or inconsistent target.\n"
            "The information displayed might be irrelevant."
        );
        setActionsEnabled(false);
        return;
    }

    const bool group = target_.isGroup();
    const ProcessInfo &first = target_.processes.first();

    setWindowTitle(target_.displayName + " - LPM Control");
    titleLabel_->setText(target_.displayName);
    if (!actionController_->isBusy()) {
        statusLabel_->clear();
    }
    scopeValue_->setText(group ? "Application group" : "Single process");
    nameValue_->setText(target_.displayName);

    size_t numOfProcesses = target_.processes.size();

    // The member table is useful for groups and unnecessary for one process.
    QGroupBox *membersGroup = qobject_cast<QGroupBox *>(membersTable_->parentWidget());
    membersGroup->setVisible(group);
    membersTable_->setRowCount(group ? numOfProcesses : 0);

    if (group) {
        double totalCpu = 0.0;
        qint64 totalMemory = 0;
        bool sameOwner = true;
        bool sameCgroup = true;

        for (const ProcessInfo &process : target_.processes) {
            totalCpu += process.cpu;
            totalMemory += process.mem;
            sameOwner = sameOwner && process.user == first.user;
            sameCgroup = sameCgroup && process.cgroup == first.cgroup;
        }

        pidValue_->setText(QString("%1 member processes").arg(numOfProcesses));
        ppidValue_->setText("Multiple");
        ownerValue_->setText(sameOwner && !first.user.isEmpty() ? first.user : "Multiple");
        stateValue_->setText("See member list");
        cpuValue_->setText(QString::number(totalCpu, 'f', 1) + " % total");
        memoryValue_->setText(formatBytes(totalMemory) + " total");
        niceValue_->setText("See member list");
        if (!niceSpin_->hasFocus()) {
            niceSpin_->setValue(first.nice);
        }
        commandValue_->setText("Multiple process command lines");
        cgroupValue_->setText(
            sameCgroup && !first.cgroup.isEmpty()
            ? first.cgroup
            : "Multiple or unavailable cgroups"
        );
        startTimeValue_->setText("Multiple");

        for (size_t row = 0; row < numOfProcesses; ++row) {
            const ProcessInfo &process = target_.processes.at(row);
            membersTable_->setItem(row, 0, new QTableWidgetItem(QString::number(process.pid)));
            membersTable_->setItem(row, 1, new QTableWidgetItem(process.name));
            membersTable_->setItem(row, 2, new QTableWidgetItem(QString::number(process.cpu, 'f', 1)));
            membersTable_->setItem(row, 3, new QTableWidgetItem(formatBytes(process.mem)));
            membersTable_->setItem(row, 4, new QTableWidgetItem(stateDescription(process.state)));
        }
    } else {
        pidValue_->setText(QString::number(first.pid));
        ppidValue_->setText(QString::number(first.ppid));
        ownerValue_->setText(first.user.isEmpty() ? "Unknown" : first.user);
        stateValue_->setText(stateDescription(first.state));
        cpuValue_->setText(QString::number(first.cpu, 'f', 1) + " %");
        memoryValue_->setText(formatBytes(first.mem));
        niceValue_->setText(QString::number(first.nice));
        if (!niceSpin_->hasFocus()) {
            niceSpin_->setValue(first.nice);
        }
        commandValue_->setText(first.cmdline.isEmpty() ? "Unavailable" : first.cmdline);
        cgroupValue_->setText(first.cgroup.isEmpty() ? "Unavailable" : first.cgroup);
        startTimeValue_->setText(QString::number(first.startTime));
    }

    setActionsEnabled(target_.isValid() && !targetExited_);
}

void ControlWindow::setActionsEnabled(bool enabled) {
    const bool available = enabled && !actionController_->isBusy();
    const bool valid = target_.isValid();
    const bool single = available && valid && !target_.isGroup() &&
        target_.processes.first().state != 'Z' && target_.processes.first().state != 'X';
    const bool stopApplicable = valid && (target_.isGroup() ||
        (target_.processes.first().state != 'Z' && target_.processes.first().state != 'X'));
    niceSpin_->setEnabled(single);
    signalCombo_->setEnabled(single);
    applyNiceButton_->setEnabled(single);
    stopButton_->setEnabled(available && stopApplicable);
    forceKillButton_->setEnabled(single);
    pauseButton_->setEnabled(single);
    resumeButton_->setEnabled(single);
    sendSignalButton_->setEnabled(single);

    // Alerts work for one process or a whole app, as long as it is still running.
    const bool alertable = valid && !targetExited_ &&
        (!target_.isGroup() || !target_.appKey.isEmpty());
    alertMetricCombo_->setEnabled(alertable);
    alertThresholdSpin_->setEnabled(alertable);
    addAlertButton_->setEnabled(alertable);
}

void ControlWindow::buildAlertsUi(QWidget *parent, QVBoxLayout *layout) {
    auto *group = new QGroupBox("Alerts", parent);
    auto *groupLayout = new QVBoxLayout(group);

    auto *row = new QHBoxLayout;
    alertMetricCombo_ = new QComboBox(group);
    alertMetricCombo_->addItem("CPU", int(AlertRule::Metric::Cpu));
    alertMetricCombo_->addItem("Memory", int(AlertRule::Metric::Memory));
    alertThresholdSpin_ = new QDoubleSpinBox(group);
    addAlertButton_ = new QPushButton("Add alert", group);
    row->addWidget(new QLabel("Notify when", group));
    row->addWidget(alertMetricCombo_);
    row->addWidget(new QLabel("is above", group));
    row->addWidget(alertThresholdSpin_);
    row->addWidget(addAlertButton_);
    row->addStretch();
    groupLayout->addLayout(row);

    alertsList_ = new QListWidget(group);
    alertsList_->setMaximumHeight(90);
    groupLayout->addWidget(alertsList_);

    auto *removeRow = new QHBoxLayout;
    removeAlertButton_ = new QPushButton("Remove selected alert", group);
    removeAlertButton_->setEnabled(false);
    removeRow->addWidget(removeAlertButton_);
    removeRow->addStretch();
    groupLayout->addLayout(removeRow);

    layout->addWidget(group);
    updateAlertUnits();

    connect(alertMetricCombo_, &QComboBox::currentIndexChanged, this, &ControlWindow::updateAlertUnits);
    connect(addAlertButton_, &QPushButton::clicked, this, &ControlWindow::addAlert);
    connect(removeAlertButton_, &QPushButton::clicked, this, &ControlWindow::removeSelectedAlert);
    connect(alertsList_, &QListWidget::currentRowChanged, this, [this](int row) {
        removeAlertButton_->setEnabled(row >= 0);
    });
}

void ControlWindow::updateAlertUnits() {
    const bool cpu = alertMetricCombo_->currentData().toInt() == int(AlertRule::Metric::Cpu);
    if (cpu) {
        // Per-process CPU can exceed 100 % on multi-core machines.
        alertThresholdSpin_->setDecimals(1);
        alertThresholdSpin_->setRange(0.1, 10000.0);
        alertThresholdSpin_->setSuffix(" %");
        alertThresholdSpin_->setValue(80.0);
    } else {
        alertThresholdSpin_->setDecimals(0);
        alertThresholdSpin_->setRange(1.0, 1024.0 * 1024.0);
        alertThresholdSpin_->setSuffix(" MiB");
        alertThresholdSpin_->setValue(1024.0);
    }
}

void ControlWindow::addAlert() {
    if (targetExited_ || !target_.isValid()) {
        return;
    }
    AlertRule rule;
    rule.displayName = target_.displayName;
    if (target_.isGroup()) {
        if (target_.appKey.isEmpty()) {
            return;
        }
        rule.target = AlertRule::Target::App;
        rule.appKey = target_.appKey;
    } else {
        const ProcessInfo &p = target_.processes.first();
        rule.target = AlertRule::Target::Process;
        rule.pid = p.pid;
        rule.startTime = p.startTime;
    }
    rule.metric = AlertRule::Metric(alertMetricCombo_->currentData().toInt());
    rule.threshold = rule.metric == AlertRule::Metric::Cpu
        ? alertThresholdSpin_->value()
        : alertThresholdSpin_->value() * kBytesPerMiB;
    AlertManager::instance().addRule(rule);   // ruleAdded -> refreshAlerts()
}

void ControlWindow::removeSelectedAlert() {
    QListWidgetItem *item = alertsList_->currentItem();
    if (!item) {
        return;
    }
    AlertManager::instance().removeRule(item->data(Qt::UserRole).toInt());
}

void ControlWindow::refreshAlerts() {
    alertsList_->clear();
    const QVector<AlertRule> rules = AlertManager::instance().rulesFor(target_);
    for (const AlertRule &rule : rules) {
        const QString metric = rule.metric == AlertRule::Metric::Cpu ? "CPU" : "Memory";
        const QString threshold = rule.metric == AlertRule::Metric::Cpu
            ? QString::number(rule.threshold, 'f', 1) + " %"
            : QString::number(rule.threshold / kBytesPerMiB, 'f', 0) + " MiB";
        auto *item = new QListWidgetItem(
            QString("%1 above %2").arg(metric, threshold), alertsList_);
        item->setData(Qt::UserRole, rule.id);
    }
    if (rules.isEmpty()) {
        auto *item = new QListWidgetItem("No alerts set", alertsList_);
        item->setFlags(Qt::NoItemFlags);
    }
    removeAlertButton_->setEnabled(false);
}

QString ControlWindow::stateDescription(char state) {
    switch (state) {
        case 'R': return "R - running or runnable";
        case 'S': return "S - interruptible sleep";
        case 'D': return "D - uninterruptible sleep";
        case 'T': return "T - stopped";
        case 't': return "t - tracing stop";
        case 'Z': return "Z - zombie";
        case 'I': return "I - idle kernel thread";
        default: return QString("%1 - unknown").arg(QChar::fromLatin1(state));
    }
}

QString ControlWindow::formatBytes(qint64 bytes) {
    static const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};

    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }

    const int decimals = unit == 0 ? 0 : 1;
    return QString("%1 %2").arg(value, 0, 'f', decimals).arg(units[unit]);
}

std::optional<ProcessInfo> ControlWindow::singleProcessForAction() const {
    if (targetExited_ || !target_.isValid() || target_.isGroup()) {
        return std::nullopt;
    }
    // Return a value copy. The process monitor replaces target_ periodically,
    // including while a modal confirmation dialog runs a nested event loop.
    return target_.processes.first();
}

void ControlWindow::presentActionResult(const ActionResult &result) {
    // use a dialog for each result so process refresh does not
    // immediately overwrite the feedback in statusLabel_.
    if (result.success) {
        showPlain(this, QMessageBox::Information, "Process action", result.message);
    } else {
        showPlain(this, QMessageBox::Warning, "Process action failed", result.message);
    }
}

void ControlWindow::auditAndPresentAction(const QString &action, const ProcessInfo &process, const ActionResult &result, const QString &successAuditResult) {
    QString auditError;
    const QString auditResult = result.success ? successAuditResult : result.message;
    if (!auditWrite(action, process.pid, process.name, auditResult, &auditError)) {
        ActionResult report = result;
        const QString warning = QString("The process action was attempted, but the audit record could not be written: %1") .arg(auditError);
        report.message += QString("\n\n%1").arg(warning);
        presentActionResult(report);
        return;
    }

    presentActionResult(result);
}

void ControlWindow::sendSelectedSignal() {
    const auto process = singleProcessForAction();
    if (!process) {
        return;
    }

    const int signal = signalCombo_->currentData().toInt();
    if (signal == SIGKILL) {
        const SafetyFinding finding = SafetyPolicy::inspectForForceKill(*process, ::getpid());
        if (finding.blocked) {
            const QString blockedMessage = "Blocked: " + finding.reason;
            auditAndPresentAction("signal", *process, {false, 0, blockedMessage}, blockedMessage);
            return;
        }

        ProcessTarget reviewedTarget;
        reviewedTarget.displayName = process->name;
        reviewedTarget.processes.append(*process);
        QMessageBox preview(QMessageBox::Critical, "Force termination",
            QString("Send SIGKILL to %1 (PID %2)?").arg(process->name).arg(process->pid),
            QMessageBox::Yes | QMessageBox::Cancel, this);
        preview.setTextFormat(Qt::PlainText);
        preview.setDefaultButton(QMessageBox::Cancel);
        preview.setDetailedText(targetPreview(reviewedTarget, ::getpid(), true));
        if (preview.exec() != QMessageBox::Yes) return;
    }

    const ActionResult result = ProcessActions::sendSignal(*process, signal);
    QString signalName = QString("signal-%1").arg(signal);
    for (const SignalDefinition &definition : supportedSignals()) {
        if (definition.number == signal) {
            signalName = definition.name;
            break;
        }
    }
    auditAndPresentAction("signal", *process, result, QString("%1 accepted").arg(signalName));
}

void ControlWindow::stopSelectedProcess() {
    if (targetExited_ || !target_.isValid() || actionController_->isBusy()) {
        return;
    }

    // setTarget() can run while the preview's nested event loop is open. Use
    // exactly the value-copy target whose members the user saw and approved.
    const ProcessTarget reviewedTarget = target_;
    const QString scope = reviewedTarget.isGroup()
        ? "this exact application group" : "this process";
    QMessageBox preview(QMessageBox::Warning, "Stop target",
        QString("Send SIGTERM to %1? LPM will wait %2 ms, then ask before SIGKILL.").arg(scope).arg(kStopTimeoutMs),
        QMessageBox::Yes | QMessageBox::Cancel, this);
    preview.setDefaultButton(QMessageBox::Cancel);
    preview.setDetailedText(targetPreview(reviewedTarget, ::getpid(), false));
    if (preview.exec() != QMessageBox::Yes) return;

    setActionsEnabled(false);
    statusLabel_->setText("Starting graceful stop…");
    if (!actionController_->startStop(reviewedTarget, kStopTimeoutMs)) {
        setActionsEnabled(target_.isValid() && !targetExited_);
        statusLabel_->setText("Could not start the Stop workflow.");
    }
}

void ControlWindow::forceKillSelectedProcess() {
    const auto process = singleProcessForAction();
    if (!process) {
        return;
    }

    const SafetyFinding finding = SafetyPolicy::inspectForForceKill(*process, ::getpid());
    if (finding.blocked) {
        const QString blockedMessage = "Blocked: " + finding.reason;
        auditAndPresentAction("force-kill", *process, {false, 0, blockedMessage}, blockedMessage);
        return;
    }

    ProcessTarget reviewedTarget;
    reviewedTarget.displayName = process->name;
    reviewedTarget.processes.append(*process);
    QMessageBox preview(QMessageBox::Critical, "Force kill process",
        QString("Send SIGKILL to %1 (PID %2)? The process cannot clean up.").arg(process->name).arg(process->pid),
        QMessageBox::Yes | QMessageBox::Cancel, this);
    preview.setTextFormat(Qt::PlainText);
    preview.setDefaultButton(QMessageBox::Cancel);
    preview.setDetailedText(targetPreview(reviewedTarget, ::getpid(), true));
    if (preview.exec() != QMessageBox::Yes) return;

    const ActionResult result = ProcessActions::sendSignal(*process, SIGKILL);
    auditAndPresentAction("force-kill", *process, result, "SIGKILL accepted");
}

void ControlWindow::pauseSelectedProcess() {
    const auto process = singleProcessForAction();
    if (!process) {
        return;
    }

    const ActionResult result = ProcessActions::sendSignal(*process, SIGSTOP);
    auditAndPresentAction("pause", *process, result, "SIGSTOP accepted");
}

void ControlWindow::resumeSelectedProcess() {
    const auto process = singleProcessForAction();
    if (!process) {
        return;
    }
    const ActionResult result = ProcessActions::sendSignal(*process, SIGCONT);
    auditAndPresentAction("resume", *process, result, "SIGCONT accepted");
}

void ControlWindow::applyNiceValue() {
    const auto process = singleProcessForAction();
    if (!process) {
        return;
    }
    const int requestedNice = niceSpin_->value();
    const ActionResult result = ProcessActions::changeNice(*process, requestedNice);
    auditAndPresentAction("renice", *process, result, result.message);
}
