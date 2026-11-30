#pragma once
#include "processes/ProcessTree.h"

#include <QGraphicsView>

class QGraphicsScene;

// Simple top-down tree: one box per node, lines from parent to child.
// Box color = CPU (green -> red). Scroll = zoom, drag = pan.
class ProcessGraphView : public QGraphicsView {
    Q_OBJECT
public:
    explicit ProcessGraphView(QWidget *parent = nullptr);

    void setTree(const ProcessNode &root);

signals:
    void nodeActivated(const QString &key); // double-click

protected:
    void wheelEvent(QWheelEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    // Draws node and its subtree; returns the node's center x.
    double place(const ProcessNode &node, int depth, double &nextLeafX);

    QGraphicsScene *scene_ = nullptr;
};
