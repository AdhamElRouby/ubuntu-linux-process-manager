#pragma once
#include "processes/ProcessTree.h"

#include <QElapsedTimer>
#include <QHash>
#include <QPixmap>
#include <QSet>
#include <QTimer>
#include <QWidget>

class QToolButton;

// Radial process map: circle size = memory, ring = CPU, hot paths glow and flow.
class ProcessGraphView : public QWidget {
    Q_OBJECT
public:
    explicit ProcessGraphView(QWidget *parent = nullptr);

    void setTree(const ProcessNode &root, bool searching = false);

signals:
    void nodeActivated(const QString &key); // double-click

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    struct Node {
        QString key, label, user, type;
        ProcessNode::Kind kind = ProcessNode::Kind::Process;
        int pid = 0;
        char state = '?';
        double cpu = 0, subtreeCpu = 0;
        qint64 mem = 0;
        int threads = 0, count = 0;
        int parent = -1, depth = 0;
        QVector<int> children;
        bool foldable = false;
        int hidden = 0;        // descendants hidden by folding
        double weight = 1, radius = 8;
        QPointF from, to, at;  // layout animation: from -> to, current = at
    };

    void addNode(const ProcessNode &src, int parent, int depth);
    void rebuild();
    void layout();
    void goHome(bool animate);
    void animateViewTo(double scale, const QPointF &offset);
    void zoomAround(double factor, const QPointF &anchor);
    void zoomAnimated(double factor);
    int nodeAt(const QPointF &screen) const;
    void toggleFold(int index);
    void updateHover(const QPointF &screen);
    void tick();
    void updateTimer();
    void applyTheme();
    QColor colorOf(const Node &n) const;
    QPointF toWorld(const QPointF &screen) const { return (screen - offset_) / scale_; }

    void paintGrid(QPainter &p) const;
    void paintRings(QPainter &p) const;
    void paintEdges(QPainter &p) const;
    void paintNodes(QPainter &p) const;
    void paintLabels(QPainter &p) const;
    void paintLegend(QPainter &p) const;
    void paintHoverCard(QPainter &p) const;

    ProcessNode source_;
    QVector<Node> nodes_;
    QSet<QString> folded_;
    QSet<QString> seen_;       // nodes whose default fold state was decided
    QSet<int> lit_;            // hovered node + its ancestors + descendants
    bool byApp_ = true;
    bool searching_ = false;
    bool needHome_ = true;
    bool homed_ = false;       // first framing jumps, later ones animate
    bool hasMotion_ = false;   // hot nodes -> keep animating
    double levelGap_ = 160;
    int maxDepth_ = 0;

    double scale_ = 1.0;
    QPointF offset_;
    double scaleFrom_ = 1, scaleTo_ = 1;
    QPointF offsetFrom_, offsetTo_;
    double viewAnim_ = 1, layoutAnim_ = 1;
    qint64 viewStart_ = 0, layoutStart_ = 0;
    QElapsedTimer clock_;
    QTimer frame_;
    QTimer clickTimer_;
    int pendingClick_ = -1;

    int hovered_ = -1;
    QPointF mouse_;
    bool pressed_ = false, dragging_ = false, swallowRelease_ = false;
    QPointF pressPos_, pressOffset_;

    QPixmap logo_;
    QToolButton *homeBtn_ = nullptr;
    QToolButton *zoomInBtn_ = nullptr;
    QToolButton *zoomOutBtn_ = nullptr;
};
