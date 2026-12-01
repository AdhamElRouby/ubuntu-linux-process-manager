#include "processes/ProcessListView.h"

#include "shared/ProcessState.h"
#include "shared/Theme.h"

#include <QHeaderView>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QStyledItemDelegate>

#include <unistd.h>

namespace {

constexpr int KeyRole = Qt::UserRole + 1;
constexpr int SortRole = Qt::UserRole + 2;
constexpr int KindRole = Qt::UserRole + 3;
constexpr int StateRole = Qt::UserRole + 4;
constexpr int OrderRole = Qt::UserRole + 5;
constexpr int RowHeight = 36;

using Kind = ProcessNode::Kind;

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
        case Col::Cpu:     return "CPU";
        case Col::Mem:     return "Memory";
        case Col::Type:    return "Type";
        case Col::State:   return "State";
    }
    return {};
}

int defaultWidth(Col col) {
    switch (col) {
        case Col::Pid:     return 80;
        case Col::User:    return 120;
        case Col::Procs:   return 72;
        case Col::Threads: return 88;
        case Col::Cpu:     return 140;
        case Col::Mem:     return 156;
        case Col::Type:    return 110;
        case Col::State:   return 150;
        case Col::Name:    return 300;
    }
    return 100;
}

bool isNumeric(Col col) {
    return col == Col::Pid || col == Col::Procs || col == Col::Threads
        || col == Col::Cpu || col == Col::Mem;
}

qint64 totalMemory() {
    static const qint64 total = [] {
        const long pages = sysconf(_SC_PHYS_PAGES);
        const long size = sysconf(_SC_PAGESIZE);
        return (pages > 0 && size > 0) ? qint64(pages) * size : qint64(8) << 30;
    }();
    return total;
}

struct Cell {
    QString text;
    QVariant sort;
};

Cell cellFor(const ProcessNode &node, Col col) {
    const bool isProcess = node.kind == Kind::Process;
    switch (col) {
        case Col::Name:    return {node.label, node.label.toLower()};
        case Col::Pid:     return isProcess ? Cell{QString::number(node.info.pid), node.info.pid} : Cell{{}, -1};
        case Col::User:    return {node.user, node.user};
        case Col::Procs:   return isProcess ? Cell{{}, 1} : Cell{QString::number(node.count), node.count};
        case Col::Threads: return {QString::number(node.threads), node.threads};
        case Col::Cpu:     return {QString::number(node.cpu, 'f', 1) + "%", node.cpu};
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

// ---- look ----

enum class Heat { Cool, Warm, Hot };

Heat cpuHeat(double cpu) {
    return cpu >= 25 ? Heat::Hot : cpu >= 8 ? Heat::Warm : Heat::Cool;
}

Heat memHeat(qint64 mem) {
    const double share = double(mem) / double(totalMemory());
    return share >= 0.15 ? Heat::Hot : share >= 0.05 ? Heat::Warm : Heat::Cool;
}

QColor heatColor(Heat heat, const QColor &cool) {
    const ThemeColors &c = Theme::colors();
    return heat == Heat::Hot ? c.hot : heat == Heat::Warm ? c.warm : cool;
}

// Works for pixel- and point-sized fonts.
void scaleFont(QFont &font, double factor) {
    if (font.pixelSize() > 0) {
        font.setPixelSize(qMax(1, qRound(font.pixelSize() * factor)));
    } else {
        font.setPointSizeF(font.pointSizeF() * factor);
    }
}

QColor withAlpha(QColor color, int alpha) {
    color.setAlpha(alpha);
    return color;
}

QColor typeColor(const QString &type) {
    const ThemeColors &c = Theme::colors();
    if (type == "app") return c.accent;
    if (type == "service") return c.info;
    if (type == "kernel") return c.violet;
    return c.muted;
}

QColor stateColor(char state) {
    const ThemeColors &c = Theme::colors();
    switch (state) {
        case 'R': return c.good;
        case 'D': return c.warm;
        case 'T': case 't': return c.info;
        case 'Z': case 'X': return c.hot;
        default:  return c.muted;
    }
}

} // namespace

// Custom painting for every cell: bars, badges, avatars, heat colors.
class ProcessRowDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QVector<Col> columns;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(RowHeight);
        return size;
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        // Selection background only; we draw the content.
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const QString text = opt.text;
        opt.text.clear();
        opt.icon = QIcon();
        opt.state &= ~QStyle::State_HasFocus;
        opt.widget->style()->drawControl(QStyle::CE_ItemViewItem, &opt, p, opt.widget);

        const ThemeColors &c = Theme::colors();
        const QModelIndex first = index.siblingAtColumn(0);
        const Kind kind = Kind(first.data(KindRole).toInt());
        const Col col = columns.value(index.column(), Col::Name);
        const int cpuColumn = int(columns.indexOf(Col::Cpu));
        const double rowCpu = index.siblingAtColumn(cpuColumn).data(SortRole).toDouble();
        const bool isCategory = kind == Kind::Category;
        const bool hot = !isCategory && cpuHeat(rowCpu) == Heat::Hot;

        QRect r = option.rect.adjusted(10, 0, -10, 0);
        QFont font = option.font;
        QColor color = c.text;
        Qt::Alignment align = (isNumeric(col) ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter;

        p->save();
        p->setRenderHint(QPainter::Antialiasing);

        if (isCategory) {
            // Small caps-style section header.
            font.setBold(true);
            scaleFont(font, 0.86);
            font.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
            color = c.muted;
            if (col == Col::Name) {
                drawText(p, r, align, text.toUpper(), font, color);
            } else if (col != Col::User && col != Col::Type) {
                drawText(p, r, align, text, font, color);
            }
            p->restore();
            return;
        }

        switch (col) {
            case Col::Name: {
                if (kind == Kind::App) {
                    const QRectF badge(r.left(), r.center().y() - 11 + 0.5, 22, 22);
                    const QColor tone = Theme::tagColor(text);
                    p->setPen(Qt::NoPen);
                    p->setBrush(withAlpha(tone, Theme::isDark() ? 60 : 40));
                    p->drawRoundedRect(badge, 6, 6);
                    QFont letter = font;
                    letter.setBold(true);
                    scaleFont(letter, 0.9);
                    drawText(p, badge.toRect(), Qt::AlignCenter, text.left(1).toUpper(), letter, tone);
                    r.setLeft(r.left() + 32);
                    font.setWeight(QFont::DemiBold);
                }
                if (kind == Kind::Process && first.parent().data(KindRole).toInt() == int(Kind::App)) {
                    r.setLeft(r.left() + 14); // line up under the app name
                } else if (kind == Kind::Process) {
                    // By process: owner-colored dot, parents in semibold.
                    const QColor owner = Theme::ownerColor(index.siblingAtColumn(columns.indexOf(Col::User)).data().toString());
                    const QPointF dot(r.left() + 5, r.center().y() + 0.5);
                    p->setPen(Qt::NoPen);
                    p->setBrush(withAlpha(owner, Theme::isDark() ? 70 : 50));
                    p->drawEllipse(dot, 7, 7);
                    p->setBrush(owner);
                    p->drawEllipse(dot, 3.5, 3.5);
                    r.setLeft(r.left() + 20);
                    if (index.model()->hasChildren(first)) {
                        font.setWeight(QFont::DemiBold);
                    }
                }
                if (hot) {
                    font.setBold(true);
                }
                drawText(p, r, align, text, font, color);
                break;
            }
            case Col::Pid:
                drawText(p, r, align, text, font, c.muted);
                break;
            case Col::User:
                if (text == "mixed") {
                    font.setItalic(true);
                }
                drawText(p, r, align, text, font, kind == Kind::Process && !columns.contains(Col::Type)
                                                      ? Theme::ownerColor(text) : c.muted);
                break;
            case Col::Procs:
            case Col::Threads:
                drawText(p, r, align, text, font, kind == Kind::Process ? c.muted : c.text);
                break;
            case Col::Cpu: {
                const Heat heat = cpuHeat(rowCpu);
                drawBar(p, r, qMin(1.0, rowCpu / 100.0), heatColor(heat, c.accent));
                if (heat != Heat::Cool) {
                    font.setBold(true);
                }
                drawText(p, r, align, text, font, heatColor(heat, c.text));
                break;
            }
            case Col::Mem: {
                const qint64 mem = index.data(SortRole).toLongLong();
                const Heat heat = memHeat(mem);
                drawBar(p, r, qMin(1.0, double(mem) / double(totalMemory())), heatColor(heat, c.violet));
                if (heat == Heat::Hot) {
                    font.setBold(true);
                }
                drawText(p, r, align, text, font, heatColor(heat, c.text));
                break;
            }
            case Col::Type:
                if (!text.isEmpty()) {
                    drawPill(p, r, text, font, typeColor(text));
                }
                break;
            case Col::State: {
                if (text.isEmpty()) {
                    break;
                }
                const QColor dot = stateColor(char(first.data(StateRole).toInt()));
                p->setPen(Qt::NoPen);
                p->setBrush(dot);
                p->drawEllipse(QPointF(r.left() + 4, r.center().y() + 0.5), 3.5, 3.5);
                drawText(p, r.adjusted(16, 0, 0, 0), align, text, font, c.muted);
                break;
            }
        }
        p->restore();
    }

private:
    static void drawText(QPainter *p, const QRect &r, Qt::Alignment align, const QString &text,
                         const QFont &font, const QColor &color) {
        p->setFont(font);
        p->setPen(color);
        p->drawText(r, align, QFontMetrics(font).elidedText(text, Qt::ElideRight, r.width()));
    }

    static void drawBar(QPainter *p, const QRect &r, double fraction, const QColor &color) {
        const double width = qMin(52, r.width() / 2);
        const QRectF track(r.left(), r.center().y() - 2, width, 5);
        p->setPen(Qt::NoPen);
        p->setBrush(Theme::colors().border);
        p->drawRoundedRect(track, 2.5, 2.5);
        if (fraction > 0.0005) {
            QRectF fill = track;
            fill.setWidth(qMax(3.0, width * fraction));
            p->setBrush(color);
            p->drawRoundedRect(fill, 2.5, 2.5);
        }
    }

    static void drawPill(QPainter *p, const QRect &r, const QString &text, QFont font, const QColor &color) {
        font.setWeight(QFont::DemiBold);
        scaleFont(font, 0.86);
        const QString label = text.left(1).toUpper() + text.mid(1);
        const QFontMetrics fm(font);
        const QRectF pill(r.left(), r.center().y() - 10 + 0.5, fm.horizontalAdvance(label) + 16, 20);
        p->setPen(Qt::NoPen);
        p->setBrush(withAlpha(color, Theme::isDark() ? 52 : 30));
        p->drawRoundedRect(pill, 10, 10);
        drawText(p, pill.toRect(), Qt::AlignCenter, label, font, color);
    }
};

namespace {

// Keeps categories in their fixed order whatever column is sorted.
class ProcessSortProxy : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override {
        const QModelIndex l = left.siblingAtColumn(0), r = right.siblingAtColumn(0);
        if (l.data(KindRole).toInt() == int(Kind::Category) && r.data(KindRole).toInt() == int(Kind::Category)) {
            const bool less = l.data(OrderRole).toInt() < r.data(OrderRole).toInt();
            return sortOrder() == Qt::AscendingOrder ? less : !less;
        }
        return QSortFilterProxyModel::lessThan(left, right);
    }
};

} // namespace

namespace {

// Draws headers itself so the sort arrow sits next to the text, not on top of it.
class ProcessHeader : public QHeaderView {
public:
    explicit ProcessHeader(QWidget *parent) : QHeaderView(Qt::Horizontal, parent) {}

protected:
    void paintSection(QPainter *p, const QRect &rect, int logical) const override {
        const ThemeColors &c = Theme::colors();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->fillRect(rect, c.surface);
        p->setPen(c.border);
        p->drawLine(rect.bottomLeft(), rect.bottomRight());

        const QString text = model()->headerData(logical, Qt::Horizontal).toString();
        const bool right = model()->headerData(logical, Qt::Horizontal, Qt::TextAlignmentRole).toInt() & Qt::AlignRight;
        const bool sorted = isSortIndicatorShown() && sortIndicatorSection() == logical;
        QFont font = this->font();
        font.setWeight(QFont::DemiBold);
        const QRect r = rect.adjusted(10, 0, -10, 0);
        p->setFont(font);
        p->setPen(sorted ? c.text : c.muted);
        p->drawText(r, (right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, text);

        if (sorted) {
            const int textWidth = QFontMetrics(font).horizontalAdvance(text);
            const qreal x = right ? r.right() - textWidth - 11 : r.left() + textWidth + 6;
            const qreal y = rect.center().y() + 0.5;
            const bool up = sortIndicatorOrder() == Qt::AscendingOrder;
            QPolygonF arrow;
            arrow << QPointF(x, up ? y + 2 : y - 2) << QPointF(x + 7, up ? y + 2 : y - 2)
                  << QPointF(x + 3.5, up ? y - 2.5 : y + 2.5);
            p->setPen(Qt::NoPen);
            p->setBrush(c.text);
            p->drawPolygon(arrow);
        }
        p->restore();
    }
};

} // namespace

ProcessListView::ProcessListView(QWidget *parent) : QTreeView(parent) {
    setHeader(new ProcessHeader(this));
    model_ = new QStandardItemModel(this);
    proxy_ = new ProcessSortProxy(this);
    proxy_->setSourceModel(model_);
    proxy_->setSortRole(SortRole);
    setModel(proxy_);

    delegate_ = new ProcessRowDelegate(this);
    setItemDelegate(delegate_);

    setSortingEnabled(true);
    setUniformRowHeights(true);
    setIndentation(18);
    setAnimated(true);
    setMouseTracking(true);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setExpandsOnDoubleClick(false); // double-click opens the control window
    header()->setHighlightSections(false);
    header()->setStretchLastSection(false);
    header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    connect(this, &QTreeView::doubleClicked, this, [this](const QModelIndex &proxyIndex) {
        const QModelIndex source = proxy_->mapToSource(proxyIndex);
        if (QStandardItem *item = model_->itemFromIndex(source.siblingAtColumn(0))) {
            emit nodeActivated(item->data(KeyRole).toString());
        }
    });
}

void ProcessListView::drawRow(QPainter *painter, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const {
    const QModelIndex first = index.siblingAtColumn(0);
    if (first.data(KindRole).toInt() == int(Kind::Category)) {
        painter->fillRect(option.rect, Theme::colors().surfaceAlt);
    } else if (first == hovered_) {
        painter->fillRect(option.rect, Theme::colors().hover);
    }
    QTreeView::drawRow(painter, option, index);
}

void ProcessListView::mouseMoveEvent(QMouseEvent *event) {
    const QModelIndex at = indexAt(event->pos()).siblingAtColumn(0);
    if (at != hovered_) {
        hovered_ = at;
        viewport()->update();
    }
    QTreeView::mouseMoveEvent(event);
}

void ProcessListView::leaveEvent(QEvent *event) {
    hovered_ = QPersistentModelIndex();
    viewport()->update();
    QTreeView::leaveEvent(event);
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
    delegate_->columns = cols;
    QStringList labels;
    for (Col col : cols) {
        labels << headerText(col);
    }
    model_->setHorizontalHeaderLabels(labels);
    for (int i = 0; i < cols.size(); ++i) {
        if (isNumeric(cols[i])) {
            model_->horizontalHeaderItem(i)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        header()->setSectionResizeMode(i, i == 0 ? QHeaderView::Stretch : QHeaderView::Interactive);
        setColumnWidth(i, defaultWidth(cols[i]));
    }
    sortByColumn(0, Qt::AscendingOrder); // by name: rows stay put
}

void ProcessListView::setTree(const ProcessNode &root, bool byApp, bool searching) {
    setMode(byApp);
    syncChildren(model_->invisibleRootItem(), root.children); // root row is hidden
    if (searching) {
        expandAll();
    }
}

QList<QStandardItem *> ProcessListView::makeRow(const ProcessNode &node, int order) {
    QList<QStandardItem *> row;
    for (Col col : columnsFor(byApp_)) {
        auto *item = new QStandardItem;
        applyCell(item, cellFor(node, col));
        row.append(item);
    }
    row.first()->setData(node.key, KeyRole);
    row.first()->setData(int(node.kind), KindRole);
    row.first()->setData(order, OrderRole);
    row.first()->setData(int(node.info.state), StateRole);
    return row;
}

void ProcessListView::updateRow(QStandardItem *nameItem, const ProcessNode &node) {
    QStandardItem *parent = nameItem->parent() ? nameItem->parent() : model_->invisibleRootItem();
    const int row = nameItem->row();
    const QVector<Col> cols = columnsFor(byApp_);
    for (int c = 0; c < cols.size(); ++c) {
        if (QStandardItem *item = (c == 0) ? nameItem : parent->child(row, c)) {
            applyCell(item, cellFor(node, cols[c]));
        }
    }
    if (nameItem->data(StateRole).toInt() != int(node.info.state)) {
        nameItem->setData(int(node.info.state), StateRole);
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
    for (int i = 0; i < nodes.size(); ++i) {
        const ProcessNode &node = nodes[i];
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
            const QList<QStandardItem *> row = makeRow(node, i);
            parent->appendRow(row);
            item = row.first();
            items_.insert(node.key, item);
            // Expand new categories and top rows.
            if (node.kind == Kind::Category || parent == model_->invisibleRootItem()) {
                setExpanded(proxy_->mapFromSource(item->index()), true);
            }
        }

        syncChildren(item, node.children);
    }
}
