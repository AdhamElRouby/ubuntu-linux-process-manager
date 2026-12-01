#pragma once
#include "processes/AppGrouper.h"
#include "shared/ProcessInfo.h"
#include "shared/ProcessTarget.h"

#include <QHash>
#include <QPointer>
#include <QWidget>

class QAction;
class QLabel;
class QLineEdit;
class QStackedWidget;
class ProcessListView;
class ProcessGraphView;

class ControlWindow;

// Part A: search, toggles, list/graph views.
class ProcessesTab : public QWidget {
    Q_OBJECT
public:
    explicit ProcessesTab(QWidget *parent = nullptr);

public slots:
    void updateProcesses(const QVector<ProcessInfo> &processes);

private:
    void refresh();
    void applyTheme();
    void openTarget(const QString &key);    // double-click
    void updateOpenWindows();
    bool findTarget(const QString &key, ProcessTarget &target) const;

    QVector<ProcessInfo> list_;
    QVector<AppGroup> groups_;
    bool byApp_ = true;
    bool graph_ = false;
    QString search_;

    QLineEdit *searchBox_ = nullptr;
    QAction *searchIcon_ = nullptr;
    QAction *clearAction_ = nullptr;
    QLabel *status_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    ProcessListView *listView_ = nullptr;
    ProcessGraphView *graphView_ = nullptr;
    QHash<QString, QPointer<ControlWindow>> windows_; // node key -> open window
};
