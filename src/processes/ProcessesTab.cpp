#include "processes/ProcessesTab.h"

#include "processes/ProcessGraphView.h"
#include "processes/ProcessListView.h"
#include "processes/ProcessTree.h"
#include "control/ControlWindow.h"
#include "shared/Theme.h"

#include <QAction>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QPushButton *segment(const QString &text, const char *side, QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("segment", side);
    return button;
}

QHBoxLayout *segmentedPair(QPushButton *left, QPushButton *right, QObject *owner) {
    auto *group = new QButtonGroup(owner);
    group->addButton(left);
    group->addButton(right);
    auto *row = new QHBoxLayout;
    row->setSpacing(0);
    row->addWidget(left);
    row->addWidget(right);
    return row;
}

int countProcesses(const ProcessNode &node) {
    int count = node.kind == ProcessNode::Kind::Process ? 1 : 0;
    for (const ProcessNode &child : node.children) {
        count += countProcesses(child);
    }
    return count;
}

} // namespace

ProcessesTab::ProcessesTab(QWidget *parent) : QWidget(parent) {
    searchBox_ = new QLineEdit(this);
    searchBox_->setPlaceholderText("Search by name, PID or user");
    searchBox_->setMaximumWidth(420);
    searchIcon_ = searchBox_->addAction(QIcon(), QLineEdit::LeadingPosition);
    clearAction_ = searchBox_->addAction(QIcon(), QLineEdit::TrailingPosition); // own icon, not the OS one
    clearAction_->setVisible(false);
    connect(clearAction_, &QAction::triggered, searchBox_, &QLineEdit::clear);

    auto *byAppBtn = segment("By app", "left", this);
    auto *byProcessBtn = segment("By process", "right", this);
    auto *listBtn = segment("List", "left", this);
    auto *graphBtn = segment("Graph", "right", this);
    auto *modeRow = segmentedPair(byAppBtn, byProcessBtn, this);
    auto *viewRow = segmentedPair(listBtn, graphBtn, this);
    byAppBtn->setChecked(byApp_);
    byProcessBtn->setChecked(!byApp_);
    listBtn->setChecked(!graph_);
    graphBtn->setChecked(graph_);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(10);
    bar->addWidget(searchBox_, 1);
    bar->addStretch();
    bar->addLayout(modeRow);
    bar->addSpacing(4);
    bar->addLayout(viewRow);

    listView_ = new ProcessListView(this);
    graphView_ = new ProcessGraphView(this);
    stack_ = new QStackedWidget(this);
    stack_->addWidget(listView_);
    stack_->addWidget(graphView_);

    status_ = new QLabel(this);
    status_->setObjectName("status");

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 12);
    layout->setSpacing(12);
    layout->addLayout(bar);
    layout->addWidget(stack_, 1);
    layout->addWidget(status_);

    connect(searchBox_, &QLineEdit::textChanged, this, [this](const QString &text) {
        search_ = text;
        clearAction_->setVisible(!text.isEmpty());
        refresh();
    });
    connect(byAppBtn, &QPushButton::toggled, this, [this](bool checked) {
        byApp_ = checked;
        refresh();
    });
    connect(graphBtn, &QPushButton::toggled, this, [this](bool checked) {
        graph_ = checked;
        stack_->setCurrentWidget(graph_ ? static_cast<QWidget *>(graphView_) : listView_);
        refresh();
    });
    connect(listView_, &ProcessListView::nodeActivated, this, &ProcessesTab::openTarget);
    connect(graphView_, &ProcessGraphView::nodeActivated, this, &ProcessesTab::openTarget);

    connect(&Theme::instance(), &Theme::changed, this, &ProcessesTab::applyTheme);
    applyTheme();
    QTimer::singleShot(0, listView_, [this] { listView_->setFocus(); }); // not the search box
}

void ProcessesTab::applyTheme() {
    searchIcon_->setIcon(Theme::glyph(Theme::Glyph::Search, Theme::colors().muted));
    clearAction_->setIcon(Theme::glyph(Theme::Glyph::Clear, Theme::colors().muted));
    listView_->viewport()->update();
}

void ProcessesTab::updateProcesses(const QVector<ProcessInfo> &processes) {
    list_ = processes;
    groups_ = groupByApp(list_);
    refresh();
    updateOpenWindows();
}

void ProcessesTab::refresh() {
    ProcessNode root = byApp_ ? buildAppTree(groups_) : buildPidTree(list_);
    const int threads = root.threads;
    root = filterTree(root, search_);
    const bool searching = !search_.trimmed().isEmpty();
    if (graph_) {
        graphView_->setTree(root, searching);
    } else {
        listView_->setTree(root, byApp_, searching);
    }

    const QLocale locale;
    if (!searching) {
        status_->setText(QString("%1 processes  ·  %2 threads  ·  updates every second")
                             .arg(locale.toString(list_.size()), locale.toString(threads)));
    } else if (const int shown = countProcesses(root)) {
        status_->setText(QString("%1 of %2 processes match “%3”")
                             .arg(locale.toString(shown), locale.toString(list_.size()), search_.trimmed()));
    } else {
        status_->setText(QString("No processes match “%1”").arg(search_.trimmed()));
    }
}

bool ProcessesTab::findTarget(const QString &key, ProcessTarget &target) const {
    if (key.startsWith("pid:")) {
        // PID + start time must match (PID reuse).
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
                target.appKey = g.key;
                return true;
            }
        }
        return false;
    }
    return false; // root and category rows don't open anything
}

void ProcessesTab::openTarget(const QString &key) {
    if (QPointer<ControlWindow> existing = windows_.value(key)) {
        existing->raise();
        existing->activateWindow();
        return;
    }
    ProcessTarget target;
    if (!findTarget(key, target)) {
        return;
    }
    auto *window = new ControlWindow(target, this);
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
