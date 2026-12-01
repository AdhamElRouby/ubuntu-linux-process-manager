#include "ControlWindow.h"
#include "SignalCatalog.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFont>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <utility>

namespace {

const QSize kDefaultControlWindowSize{760, 620};
const int kMinNiceValue = -20, kMaxNiceValue = 19;

} // namespace

ControlWindow::ControlWindow(ProcessTarget target, QWidget * parent) 
    : QDialog(parent), target_(std::move(target)) {
    
    // Modeless: it keeps the user able to use the main LPM window
    setModal(false);
    resize(kDefaultControlWindowSize);
    
    buildUi();
    renderTarget();
}

void ControlWindow::buildUi() {
    auto *mainLayout = new QVBoxLayout(this);

    // Title
    titleLabel_ = new QLabel(this);
    // treat the title as plaintext. the default for QT is `AutoText` which might
    // interpret something like <worker> as HTML.
    titleLabel_->setTextFormat(Qt::PlainText);
    QFont titleFont = titleLabel_->font();
    titleFont.setPointSize(titleFont.pointSize() + 3);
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

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(buttons);

    setActionsEnabled(false);
}

// TODO(Ahmed): placeholder so the build links — replace with the real implementation.
void ControlWindow::renderTarget() {}

// TODO(Ahmed): placeholder so the build links — replace with the real implementation.
void ControlWindow::setActionsEnabled(bool enabled) {
    Q_UNUSED(enabled);
}
