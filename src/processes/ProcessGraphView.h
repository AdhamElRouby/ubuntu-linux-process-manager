#pragma once
#include "processes/ProcessTree.h"

#include <QGraphicsView>

class QGraphicsScene;

// Top-down tree of boxes. Color = CPU, scroll = zoom, drag = pan.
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
    // Returns the node's center x.
    double place(const ProcessNode &node, int depth, double &nextLeafX);

    QGraphicsScene *scene_ = nullptr;
};
