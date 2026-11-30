#pragma once
#include "processes/AppGrouper.h"
#include "shared/ProcessInfo.h"
#include "shared/ProcessTarget.h"

#include <QHash>
#include <QPointer>
#include <QVector>
#include <QWidget>

class QLineEdit;
class QStackedWidget;
class ProcessListView;
class ProcessGraphView;

// TODO: switch to Person B's ControlWindow once its .cpp exists:
//   #include "control/ControlWindow.h"  +  using ControlDialog = ControlWindow;
class TargetPreviewDialog;
using ControlDialog = TargetPreviewDialog;

// Part A: search + toggles + list/graph views. Never reads /proc itself;
// it reacts to ProcessMonitor::processesUpdated.
class ProcessesTab : public QWidget {
    Q_OBJECT
public:
    explicit ProcessesTab(QWidget *parent = nullptr);

public slots:
    void updateProcesses(const QVector<ProcessInfo> &processes);

private:
    void refresh();                         // the one path to the screen
    void openTarget(const QString &key);    // double-click
    void updateOpenWindows();
    bool findTarget(const QString &key, ProcessTarget &target) const;

    QVector<ProcessInfo> list_;
    QVector<AppGroup> groups_;
    bool byApp_ = true;
    bool graph_ = false;
    QString search_;

    QLineEdit *searchBox_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    ProcessListView *listView_ = nullptr;
    ProcessGraphView *graphView_ = nullptr;
    QHash<QString, QPointer<ControlDialog>> windows_; // node key -> open window
};
