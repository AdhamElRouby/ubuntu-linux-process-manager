#pragma once
#include "processes/ProcessTree.h"

#include <QHash>
#include <QTreeView>

class QStandardItem;
class QStandardItemModel;
class QSortFilterProxyModel;

// Table with expandable rows. Updates rows in place (matched by node key)
// so expanded rows, selection and scroll position survive each refresh.
class ProcessListView : public QTreeView {
    Q_OBJECT
public:
    explicit ProcessListView(QWidget *parent = nullptr);

    // byApp picks the column set; searching expands everything.
    void setTree(const ProcessNode &root, bool byApp, bool searching);

signals:
    void nodeActivated(const QString &key); // double-click

private:
    void setMode(bool byApp);
    void syncChildren(QStandardItem *parent, const QVector<ProcessNode> &nodes);
    QList<QStandardItem *> makeRow(const ProcessNode &node);
    void updateRow(QStandardItem *nameItem, const ProcessNode &node);
    void forgetSubtree(QStandardItem *item);

    QStandardItemModel *model_ = nullptr;
    QSortFilterProxyModel *proxy_ = nullptr;
    QHash<QString, QStandardItem *> items_; // key -> name-column item
    bool byApp_ = true;
    bool modeSet_ = false;
};
