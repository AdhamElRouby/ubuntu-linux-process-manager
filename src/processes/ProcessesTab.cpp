#include "processes/ProcessesTab.h"

#include "processes/ProcessGraphView.h"
#include "processes/ProcessListView.h"
#include "processes/ProcessTree.h"
#include "processes/TargetPreviewDialog.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRadioButton>
#include <QStackedWidget>
#include <QVBoxLayout>

ProcessesTab::ProcessesTab(QWidget *parent) : QWidget(parent) {
    // --- top bar: search + two toggles ---
    searchBox_ = new QLineEdit(this);
    searchBox_->setPlaceholderText("Search name, PID or user…");
    searchBox_->setClearButtonEnabled(true);

    auto *byAppBtn = new QRadioButton("By app", this);
    auto *byProcessBtn = new QRadioButton("By process", this);
    auto *listBtn = new QRadioButton("List", this);
    auto *graphBtn = new QRadioButton("Graph", this);
    byAppBtn->setChecked(byApp_);
    byProcessBtn->setChecked(!byApp_);
    listBtn->setChecked(!graph_);
    graphBtn->setChecked(graph_);

    // Separate groups so each pair is exclusive on its own.
    auto *groupMode = new QButtonGroup(this);
    groupMode->addButton(byAppBtn);
    groupMode->addButton(byProcessBtn);
    auto *groupView = new QButtonGroup(this);
    groupView->addButton(listBtn);
    groupView->addButton(graphBtn);

    auto *bar = new QHBoxLayout;
    bar->addWidget(searchBox_, 1);
    bar->addSpacing(12);
    bar->addWidget(new QLabel("View:", this));
    bar->addWidget(byAppBtn);
    bar->addWidget(byProcessBtn);
    bar->addSpacing(12);
    bar->addWidget(listBtn);
    bar->addWidget(graphBtn);

    // --- views (only one visible at a time) ---
    listView_ = new ProcessListView(this);
    graphView_ = new ProcessGraphView(this);
    stack_ = new QStackedWidget(this);
    stack_->addWidget(listView_);
    stack_->addWidget(graphView_);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(bar);
    layout->addWidget(stack_, 1);

    // --- every trigger ends in refresh() ---
    connect(searchBox_, &QLineEdit::textChanged, this, [this](const QString &text) {
        search_ = text;
        refresh();
    });
    connect(byAppBtn, &QRadioButton::toggled, this, [this](bool checked) {
        byApp_ = checked;
        refresh();
    });
    connect(graphBtn, &QRadioButton::toggled, this, [this](bool checked) {
        graph_ = checked;
        stack_->setCurrentWidget(graph_ ? static_cast<QWidget *>(graphView_) : listView_);
        refresh();
    });
    connect(listView_, &ProcessListView::nodeActivated, this, &ProcessesTab::openTarget);
    connect(graphView_, &ProcessGraphView::nodeActivated, this, &ProcessesTab::openTarget);
}

void ProcessesTab::updateProcesses(const QVector<ProcessInfo> &processes) {
    list_ = processes;
    groups_ = groupByApp(list_);
    refresh();
    updateOpenWindows();
}

void ProcessesTab::refresh() {
    ProcessNode root = byApp_ ? buildAppTree(groups_) : buildPidTree(list_);
    root = filterTree(root, search_);
    if (graph_) {
        graphView_->setTree(root);
    } else {
        listView_->setTree(root, byApp_, !search_.trimmed().isEmpty());
    }
}

bool ProcessesTab::findTarget(const QString &key, ProcessTarget &target) const {
    if (key.startsWith("pid:")) {
        // Alive only if PID *and* start time still match (PID reuse safe).
        for (const ProcessInfo &p : list_) {
            if (processKey(p) == key) {
                target.displayName = p.name;
                target.processes = {p};
                target.kind = ProcessTarget::Kind::SingleProcess;
                return true;
            }
        }
        return false;
    }
    if (key.startsWith("app:")) {
        for (const AppGroup &g : groups_) {
            if (appKey(g) == key) {
                target.displayName = g.displayName;
                target.processes = g.processes;
                target.kind = ProcessTarget::Kind::ApplicationGroup;
                return true;
            }
        }
        return false;
    }
    return false; // root and category rows don't open anything
}

void ProcessesTab::openTarget(const QString &key) {
    if (QPointer<ControlDialog> existing = windows_.value(key)) {
        existing->raise();
        existing->activateWindow();
        return;
    }
    ProcessTarget target;
    if (!findTarget(key, target)) {
        return;
    }
    auto *window = new ControlDialog(target, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    windows_.insert(key, window);
    window->show();
}

void ProcessesTab::updateOpenWindows() {
    for (auto it = windows_.begin(); it != windows_.end();) {
        if (it.value().isNull()) { // closed by the user
            it = windows_.erase(it);
            continue;
        }
        ProcessTarget target;
        if (findTarget(it.key(), target)) {
            it.value()->setTarget(target);
            ++it;
        } else {
            it.value()->markTargetExited();
            it = windows_.erase(it); // stop tracking; the window stays open
        }
    }
}
