#include "MainWindow.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QTabWidget>
#include <QToolButton>
#include "processes/ProcessMonitor.h"
#include "processes/ProcessesTab.h"
#include "performance/PerformanceTab.h"
#include "performance/StatsBar.h"
#include "performance/SystemStats.h"
#include "activity/ActivityTab.h"
#include "alerts/AlertManager.h"
#include "alerts/Notifier.h"
#include "shared/Theme.h"

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Proctor");
    resize(1180, 760);

    monitor_ = new ProcessMonitor(this);
    auto *processesTab = new ProcessesTab;
    connect(monitor_, &ProcessMonitor::processesUpdated,
            processesTab, &ProcessesTab::updateProcesses);
    systemStats_ = new SystemStats(this);
    connect(monitor_, &ProcessMonitor::processesUpdated,
            systemStats_, &SystemStats::update);
    AlertManager &alerts = AlertManager::instance();
    connect(monitor_, &ProcessMonitor::processesUpdated,
            &alerts, &AlertManager::onProcessesUpdated);
    auto *notifier = new Notifier(this);
    connect(&alerts, &AlertManager::alertTriggered, notifier, &Notifier::notify);

    // Header: brand on the left, tabs in the middle, stats bar + theme toggle on the right.
    auto *brand = new QWidget;
    auto *brandRow = new QHBoxLayout(brand);
    brandRow->setContentsMargins(18, 0, 14, 0);
    brandRow->setSpacing(8);
    auto *logo = new QLabel;
    auto *name = new QLabel("Proctor");
    name->setObjectName("brand");
    brandRow->addWidget(logo);
    brandRow->addWidget(name);

    auto *toggleBox = new QWidget;
    auto *toggleRow = new QHBoxLayout(toggleBox);
    toggleRow->setContentsMargins(0, 0, 14, 0);
    toggleRow->setSpacing(14);
    auto *statsBar = new StatsBar(systemStats_);
    toggleRow->addWidget(statsBar);
    auto *toggle = new QToolButton;
    toggle->setObjectName("themeToggle");
    toggle->setIconSize(QSize(18, 18));
    toggle->setCursor(Qt::PointingHandCursor);
    toggleRow->addWidget(toggle);
    connect(toggle, &QToolButton::clicked, this, [] { Theme::toggle(); });

    auto *tabs = new QTabWidget(this);
    tabs->setDocumentMode(true);
    tabs->setCornerWidget(brand, Qt::TopLeftCorner);
    tabs->setCornerWidget(toggleBox, Qt::TopRightCorner);
    tabs->addTab(processesTab, "Processes");
    auto *performanceTab = new PerformanceTab(systemStats_);
    tabs->addTab(performanceTab, "Performance");
    tabs->addTab(new ActivityTab, "Activity");
    setCentralWidget(tabs);
    connect(statsBar, &StatsBar::clicked, tabs, [tabs, performanceTab] {
        tabs->setCurrentWidget(performanceTab);
    });

    auto applyTheme = [logo, toggle] {
        const ThemeColors &c = Theme::colors();
        logo->setPixmap(Theme::logo(26, c.accent));
        toggle->setIcon(Theme::glyph(Theme::isDark() ? Theme::Glyph::Sun : Theme::Glyph::Moon, c.muted, 18));
        toggle->setToolTip(Theme::isDark() ? "Switch to light mode" : "Switch to dark mode");
    };
    connect(&Theme::instance(), &Theme::changed, this, applyTheme);
    applyTheme();

    monitor_->start(1000);
}
