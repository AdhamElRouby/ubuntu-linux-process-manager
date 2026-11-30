#include "processes/ProcessListView.h"

#include "shared/ProcessState.h"

#include <QHeaderView>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>

namespace {

constexpr int KeyRole = Qt::UserRole + 1;
constexpr int SortRole = Qt::UserRole + 2;

enum class Col { Name, Pid, User, Procs, Threads, Cpu, Mem, Type, State };

QVector<Col> columnsFor(bool byApp) {
    if (byApp) {
        return {Col::Name, Col::Pid, Col::User, Col::Procs, Col::Threads, Col::Cpu, Col::Mem, Col::Type};
    }
    return {Col::Name, Col::Pid, Col::User, Col::Threads, Col::Cpu, Col::Mem, Col::State};
}

QString headerText(Col col) {
    switch (col) {
        case Col::Name:    return "Name";
        case Col::Pid:     return "PID";
        case Col::User:    return "User";
        case Col::Procs:   return "Procs";
        case Col::Threads: return "Threads";
        case Col::Cpu:     return "CPU %";
        case Col::Mem:     return "Memory";
        case Col::Type:    return "Type";
        case Col::State:   return "State";
    }
    return {};
}

bool isNumeric(Col col) {
    return col == Col::Pid || col == Col::Procs || col == Col::Threads
        || col == Col::Cpu || col == Col::Mem;
}

QString formatBytes(qint64 bytes) {
    const double kb = 1024.0, mb = kb * 1024, gb = mb * 1024;
    if (bytes >= gb) return QString::number(bytes / gb, 'f', 1) + " GB";
    if (bytes >= mb) return QString::number(bytes / mb, 'f', 1) + " MB";
    if (bytes >= kb) return QString::number(bytes / kb, 'f', 0) + " KB";
    return QString::number(bytes) + " B";
}

struct Cell {
    QString text;
    QVariant sort;
};

Cell cellFor(const ProcessNode &node, Col col) {
    const bool isProcess = node.kind == ProcessNode::Kind::Process;
    switch (col) {
        case Col::Name:    return {node.label, node.label.toLower()};
        case Col::Pid:     return isProcess ? Cell{QString::number(node.info.pid), node.info.pid} : Cell{{}, -1};
        case Col::User:    return {node.user, node.user};
        case Col::Procs:   return isProcess ? Cell{{}, 1} : Cell{QString::number(node.count), node.count};
        case Col::Threads: return {QString::number(node.threads), node.threads};
        case Col::Cpu:     return {QString::number(node.cpu, 'f', 1), node.cpu};
        case Col::Mem:     return {formatBytes(node.mem), node.mem};
        case Col::Type:    return {node.type, node.type};
        case Col::State: {
            const QString s = isProcess ? stateName(node.info.state) : QString();
            return {s, s};
        }
    }
    return {};
}

void applyCell(QStandardItem *item, const Cell &cell) {
    if (item->text() != cell.text) {
        item->setText(cell.text);
    }
    if (item->data(SortRole) != cell.sort) {
        item->setData(cell.sort, SortRole);
    }
}

} // namespace

ProcessListView::ProcessListView(QWidget *parent) : QTreeView(parent) {
    model_ = new QStandardItemModel(this);
    proxy_ = new QSortFilterProxyModel(this);
    proxy_->setSourceModel(model_);
    proxy_->setSortRole(SortRole);
    setModel(proxy_);

    setSortingEnabled(true);
    setUniformRowHeights(true);
    setIndentation(14);
    setAlternatingRowColors(true);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setExpandsOnDoubleClick(false); // double-click opens the control window

    connect(this, &QTreeView::doubleClicked, this, [this](const QModelIndex &proxyIndex) {
        const QModelIndex source = proxy_->mapToSource(proxyIndex);
        if (QStandardItem *item = model_->itemFromIndex(source.siblingAtColumn(0))) {
            emit nodeActivated(item->data(KeyRole).toString());
        }
    });
}

void ProcessListView::setMode(bool byApp) {
    if (modeSet_ && byApp == byApp_) {
        return;
    }
    modeSet_ = true;
    byApp_ = byApp;
    model_->clear();
    items_.clear();

    const QVector<Col> cols = columnsFor(byApp);
    QStringList labels;
    for (Col col : cols) {
        labels << headerText(col);
    }
    model_->setHorizontalHeaderLabels(labels);
    setColumnWidth(0, 260);
    sortByColumn(int(cols.indexOf(Col::Cpu)), Qt::DescendingOrder);
}

void ProcessListView::setTree(const ProcessNode &root, bool byApp, bool searching) {
    setMode(byApp);
    // The "This computer" root is not shown in the list; its children are the top rows.
    syncChildren(model_->invisibleRootItem(), root.children);
    if (searching) {
        expandAll();
    }
}

QList<QStandardItem *> ProcessListView::makeRow(const ProcessNode &node) {
    QList<QStandardItem *> row;
    for (Col col : columnsFor(byApp_)) {
        auto *item = new QStandardItem;
        if (isNumeric(col)) {
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        row.append(item);
    }
    row.first()->setData(node.key, KeyRole);
    updateRow(row.first(), node);
    return row;
}

void ProcessListView::updateRow(QStandardItem *nameItem, const ProcessNode &node) {
    QStandardItem *parent = nameItem->parent() ? nameItem->parent() : model_->invisibleRootItem();
    const int row = nameItem->row();
    const QVector<Col> cols = columnsFor(byApp_);
    for (int c = 0; c < cols.size(); ++c) {
        QStandardItem *item = (c == 0) ? nameItem : parent->child(row, c);
        if (item) {
            applyCell(item, cellFor(node, cols[c]));
        }
    }
}

void ProcessListView::forgetSubtree(QStandardItem *item) {
    items_.remove(item->data(KeyRole).toString());
    for (int r = 0; r < item->rowCount(); ++r) {
        forgetSubtree(item->child(r, 0));
    }
}

void ProcessListView::syncChildren(QStandardItem *parent, const QVector<ProcessNode> &nodes) {
    QSet<QString> wanted;
    for (const ProcessNode &node : nodes) {
        wanted.insert(node.key);
    }

    // 1. Remove rows that are gone (exited or filtered out).
    for (int r = parent->rowCount() - 1; r >= 0; --r) {
        QStandardItem *child = parent->child(r, 0);
        if (!wanted.contains(child->data(KeyRole).toString())) {
            forgetSubtree(child);
            parent->removeRow(r);
        }
    }

    // 2. Update existing rows, add new ones.
    for (const ProcessNode &node : nodes) {
        QStandardItem *item = items_.value(node.key);
        if (item) {
            QStandardItem *currentParent = item->parent() ? item->parent() : model_->invisibleRootItem();
            if (currentParent != parent) { // moved under a different parent
                forgetSubtree(item);
                currentParent->removeRow(item->row());
                item = nullptr;
            }
        }

        if (item) {
            updateRow(item, node);
        } else {
            const QList<QStandardItem *> row = makeRow(node);
            parent->appendRow(row);
            item = row.first();
            items_.insert(node.key, item);
            // Open categories (By app) and top rows (By process) when they first appear.
            if (node.kind == ProcessNode::Kind::Category || parent == model_->invisibleRootItem()) {
                setExpanded(proxy_->mapFromSource(item->index()), true);
            }
        }

        syncChildren(item, node.children);
    }
}
