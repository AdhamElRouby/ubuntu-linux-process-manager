#pragma once
#include "shared/AuditLog.h"

#include <QIcon>
#include <QSet>
#include <QVector>
#include <QWidget>

class QAction;
class QComboBox;
class QFileSystemWatcher;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

// Part C: every action taken from the app, read from the audit log, with filters.
// Updates live when this app writes an entry or the file changes on disk.
class ActivityTab : public QWidget {
    Q_OBJECT
public:
    explicit ActivityTab(QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void readNew(); // reads the lines appended to audit.log since the last read
    void refresh(); // rebuilds the table from entries_ and the filters
    void applyTheme();
    QTreeWidgetItem *makeItem(const AuditEntry &entry) const;

    QVector<AuditEntry> entries_; // oldest first
    QSet<QString> actions_;       // action names already offered in the filter
    qint64 readPos_ = 0;
    bool loaded_ = false;
    QIcon outcomeIcons_[4];

    QComboBox *actionFilter_ = nullptr;
    QComboBox *timeFilter_ = nullptr;
    QLineEdit *search_ = nullptr;
    QAction *searchIcon_ = nullptr;
    QAction *clearAction_ = nullptr;
    QTreeWidget *table_ = nullptr;
    QLabel *empty_ = nullptr;
    QLabel *status_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    QFileSystemWatcher *watcher_ = nullptr;
};
