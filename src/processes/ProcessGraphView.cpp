#include "processes/ProcessGraphView.h"

#include <QFontMetrics>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QMouseEvent>
#include <QWheelEvent>

namespace {

constexpr double BoxW = 130;
constexpr double BoxH = 40;
constexpr double GapX = 16;
constexpr double GapY = 50;
constexpr int KeyData = 0;

QColor colorFor(const ProcessNode &node) {
    if (node.kind == ProcessNode::Kind::Root || node.kind == ProcessNode::Kind::Category) {
        return QColor(225, 228, 235);
    }
    const double t = qBound(0.0, node.cpu / 50.0, 1.0); // 0% green ... 50%+ red
    return QColor::fromHsv(int(120 * (1.0 - t)), 110, 235);
}

} // namespace

ProcessGraphView::ProcessGraphView(QWidget *parent) : QGraphicsView(parent) {
    scene_ = new QGraphicsScene(this);
    setScene(scene_);
    setRenderHint(QPainter::Antialiasing);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
}

void ProcessGraphView::setTree(const ProcessNode &root) {
    scene_->clear(); // simple: redraw everything; zoom and scroll stay
    double nextLeafX = 0;
    place(root, 0, nextLeafX);
    scene_->setSceneRect(scene_->itemsBoundingRect().adjusted(-40, -40, 40, 40));
}

double ProcessGraphView::place(const ProcessNode &node, int depth, double &nextLeafX) {
    const double y = depth * (BoxH + GapY);

    // Children first, so a parent is centered above them.
    QVector<double> childXs;
    for (const ProcessNode &child : node.children) {
        childXs.append(place(child, depth + 1, nextLeafX));
    }

    double x;
    if (childXs.isEmpty()) {
        x = nextLeafX + BoxW / 2;
        nextLeafX += BoxW + GapX;
    } else {
        x = (childXs.first() + childXs.last()) / 2;
    }

    const QPen linePen(QColor(160, 165, 175));
    for (double cx : childXs) {
        auto *line = scene_->addLine(x, y + BoxH, cx, y + BoxH + GapY, linePen);
        line->setZValue(0);
    }

    auto *box = scene_->addRect(x - BoxW / 2, y, BoxW, BoxH, QPen(QColor(120, 125, 135)), colorFor(node));
    box->setZValue(1);
    box->setData(KeyData, node.key);
    box->setToolTip(QString("%1\nCPU %2%").arg(node.label).arg(node.cpu, 0, 'f', 1));

    QString line2 = QString("%1%").arg(node.cpu, 0, 'f', 1);
    if (node.kind == ProcessNode::Kind::Process) {
        line2 = QString("PID %1 · %2").arg(node.info.pid).arg(line2);
    }
    auto *text = new QGraphicsSimpleTextItem(box);
    const QFontMetrics fm(text->font());
    text->setText(fm.elidedText(node.label, Qt::ElideRight, int(BoxW - 10)) + "\n" + line2);
    const QRectF r = text->boundingRect();
    text->setPos(x - r.width() / 2, y + (BoxH - r.height()) / 2);

    return x;
}

void ProcessGraphView::wheelEvent(QWheelEvent *event) {
    const double factor = event->angleDelta().y() > 0 ? 1.15 : 1 / 1.15;
    scale(factor, factor);
}

void ProcessGraphView::mouseDoubleClickEvent(QMouseEvent *event) {
    QGraphicsItem *item = itemAt(event->pos());
    while (item && !item->data(KeyData).isValid()) {
        item = item->parentItem(); // the text sits inside the box
    }
    if (item) {
        emit nodeActivated(item->data(KeyData).toString());
        return;
    }
    QGraphicsView::mouseDoubleClickEvent(event);
}
