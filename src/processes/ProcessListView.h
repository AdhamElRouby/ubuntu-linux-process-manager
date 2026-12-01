#pragma once
#include "processes/ProcessTree.h"

#include <QHash>
#include <QPersistentModelIndex>
#include <QTreeView>

class QStandardItem;
class QStandardItemModel;
class QSortFilterProxyModel;
class ProcessRowDelegate;

// Expandable table; rows update in place by key so UI state survives refreshes.
class ProcessListView : public QTreeView {
    Q_OBJECT
public:
    explicit ProcessListView(QWidget *parent = nullptr);

    void setTree(const ProcessNode &root, bool byApp, bool searching);

signals:
    void nodeActivated(const QString &key); // double-click

protected:
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void setMode(bool byApp);
    void syncChildren(QStandardItem *parent, const QVector<ProcessNode> &nodes);
    QList<QStandardItem *> makeRow(const ProcessNode &node, int order);
    void updateRow(QStandardItem *nameItem, const ProcessNode &node);
    void forgetSubtree(QStandardItem *item);

    QStandardItemModel *model_ = nullptr;
    QSortFilterProxyModel *proxy_ = nullptr;
    ProcessRowDelegate *delegate_ = nullptr;
    QHash<QString, QStandardItem *> items_; // key -> name-column item
    QPersistentModelIndex hovered_;
    bool byApp_ = true;
    bool modeSet_ = false;
};
