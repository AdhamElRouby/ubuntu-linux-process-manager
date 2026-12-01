#include "processes/ProcessGraphView.h"

#include "shared/ProcessState.h"
#include "shared/Theme.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

using Kind = ProcessNode::Kind;

constexpr double LeafSpacing = 30;   // world px between neighbouring leaves
constexpr double MinLevelGap = 150;
constexpr int FoldThreshold = 15;    // nodes with more children start folded
constexpr int LayoutAnimMs = 460;
constexpr int ViewAnimMs = 480;

QPointF polar(double radius, double angle) {
    return {radius * std::cos(angle), radius * std::sin(angle)};
}

double easeOut(double t) {
    return 1 - std::pow(1 - t, 3);
}

QPointF lerp(const QPointF &a, const QPointF &b, double t) {
    return a + (b - a) * t;
}

QColor withAlpha(QColor color, int alpha) {
    color.setAlpha(alpha);
    return color;
}

QColor mix(const QColor &a, const QColor &b, double t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

enum class Heat { Cool, Warm, Hot };

Heat heatOf(double cpu) {
    return cpu >= 25 ? Heat::Hot : cpu >= 8 ? Heat::Warm : Heat::Cool;
}

QColor heatColor(double cpu) {
    const ThemeColors &c = Theme::colors();
    switch (heatOf(cpu)) {
        case Heat::Hot:  return c.hot;
        case Heat::Warm: return c.warm;
        case Heat::Cool: return c.good;
    }
    return c.good;
}

int countDescendants(const ProcessNode &node) {
    int count = 0;
    for (const ProcessNode &child : node.children) {
        count += 1 + countDescendants(child);
    }
    return count;
}

// CPU of a node plus everything below it (aggregates already hold the sum).
double subtreeCpu(const ProcessNode &node) {
    if (node.kind != Kind::Process) {
        return node.cpu;
    }
    double sum = node.cpu;
    for (const ProcessNode &child : node.children) {
        sum += subtreeCpu(child);
    }
    return sum;
}

// Curved radial link, like d3's linkRadial.
QPainterPath edgePath(const QPointF &a, const QPointF &b) {
    const double ra = std::hypot(a.x(), a.y());
    const double rb = std::hypot(b.x(), b.y());
    const double tb = std::atan2(b.y(), b.x());
    const double ta = ra < 1 ? tb : std::atan2(a.y(), a.x());
    const double mid = (ra + rb) / 2;
    QPainterPath path(a);
    path.cubicTo(polar(mid, ta), polar(mid, tb), b);
    return path;
}

QToolButton *canvasButton(Theme::Glyph glyph, const QString &tip, QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setObjectName("canvasButton");
    button->setToolTip(tip);
    button->setIconSize(QSize(16, 16));
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("glyph", int(glyph));
    return button;
}

} // namespace

ProcessGraphView::ProcessGraphView(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    clock_.start();

    frame_.setTimerType(Qt::PreciseTimer);
    connect(&frame_, &QTimer::timeout, this, &ProcessGraphView::tick);
    clickTimer_.setSingleShot(true);
    connect(&clickTimer_, &QTimer::timeout, this, [this] { toggleFold(pendingClick_); });

    homeBtn_ = canvasButton(Theme::Glyph::Home, "Back to overview (H)", this);
    zoomOutBtn_ = canvasButton(Theme::Glyph::Minus, "Zoom out (−)", this);
    zoomInBtn_ = canvasButton(Theme::Glyph::Plus, "Zoom in (+)", this);
    connect(homeBtn_, &QToolButton::clicked, this, [this] { goHome(true); });
    connect(zoomInBtn_, &QToolButton::clicked, this, [this] { zoomAnimated(1.4); });
    connect(zoomOutBtn_, &QToolButton::clicked, this, [this] { zoomAnimated(1 / 1.4); });

    connect(&Theme::instance(), &Theme::changed, this, &ProcessGraphView::applyTheme);
    applyTheme();
}

void ProcessGraphView::applyTheme() {
    const ThemeColors &c = Theme::colors();
    logo_ = Theme::logo(96, c.accent);
    for (QToolButton *button : {homeBtn_, zoomInBtn_, zoomOutBtn_}) {
        button->setIcon(Theme::glyph(Theme::Glyph(button->property("glyph").toInt()), c.text, 16));
    }
    update();
}

// ---------------------------------------------------------------- data

void ProcessGraphView::setTree(const ProcessNode &root, bool searching) {
    bool byApp = false;
    for (const ProcessNode &child : root.children) {
        byApp = byApp || child.kind == Kind::Category;
    }
    if (byApp != byApp_ || searching != searching_) {
        needHome_ = true; // new shape: frame it again
    }
    byApp_ = byApp;
    searching_ = searching;
    source_ = root;
    rebuild();
    if (needHome_ && width() > 0) {
        goHome(homed_);
    }
}

void ProcessGraphView::addNode(const ProcessNode &src, int parent, int depth) {
    Node n;
    n.key = src.key;
    n.label = src.label;
    n.kind = src.kind;
    n.user = src.user;
    n.type = src.kind == Kind::Category ? src.key.mid(4) : src.type;
    n.pid = src.info.pid;
    n.state = src.info.state;
    n.cpu = src.cpu;
    n.subtreeCpu = subtreeCpu(src);
    n.mem = src.mem;
    n.threads = src.threads;
    n.count = src.count;
    n.parent = parent;
    n.depth = depth;
    n.foldable = !src.children.isEmpty() && src.kind != Kind::Root;

    if (!seen_.contains(src.key)) { // big fans (e.g. kernel threads) start folded
        seen_.insert(src.key);
        if (src.children.size() > FoldThreshold && src.kind != Kind::Root && src.kind != Kind::Category) {
            folded_.insert(src.key);
        }
    }
    const bool folded = n.foldable && folded_.contains(src.key) && !searching_;

    const int index = nodes_.size();
    nodes_.append(n);
    if (parent >= 0) {
        nodes_[parent].children.append(index);
    }
    if (folded) {
        nodes_[index].hidden = countDescendants(src);
        return;
    }
    for (const ProcessNode &child : src.children) {
        addNode(child, index, depth + 1);
    }
}

void ProcessGraphView::rebuild() {
    QHash<QString, QPointF> previous;
    for (const Node &n : nodes_) {
        previous.insert(n.key, n.at);
    }
    const bool firstTime = nodes_.isEmpty();

    nodes_.clear();
    addNode(source_, -1, 0);
    layout();

    // Animate from where things were; new nodes grow out of their parent.
    bool moved = false;
    for (Node &n : nodes_) {
        if (previous.contains(n.key)) {
            n.from = previous.value(n.key);
        } else if (n.parent >= 0 && previous.contains(nodes_[n.parent].key)) {
            n.from = previous.value(nodes_[n.parent].key);
        } else {
            n.from = firstTime ? QPointF(0, 0) : n.to;
        }
        moved = moved || QLineF(n.from, n.to).length() > 0.5;
        n.at = n.from;
    }
    if (moved) {
        layoutAnim_ = 0;
        layoutStart_ = clock_.elapsed();
    } else {
        layoutAnim_ = 1;
        for (Node &n : nodes_) {
            n.at = n.to;
        }
    }

    hasMotion_ = false;
    for (const Node &n : nodes_) {
        hasMotion_ = hasMotion_ || (n.kind != Kind::Root && heatOf(n.subtreeCpu) != Heat::Cool);
    }

    hovered_ = -1;
    if (underMouse()) {
        updateHover(mouse_);
    }
    updateTimer();
    update();
}

void ProcessGraphView::layout() {
    // Leaf weights, bottom-up (children always come after their parent).
    maxDepth_ = 0;
    qint64 maxAppMem = 1, maxProcMem = 1;
    for (int i = nodes_.size() - 1; i >= 0; --i) {
        Node &n = nodes_[i];
        n.weight = n.children.isEmpty() ? (n.hidden ? 1.6 : 1.0) : 0.0;
        for (int child : n.children) {
            n.weight += nodes_[child].weight;
        }
        maxDepth_ = qMax(maxDepth_, n.depth);
        if (n.kind == Kind::App) maxAppMem = qMax(maxAppMem, n.mem);
        if (n.kind == Kind::Process) maxProcMem = qMax(maxProcMem, n.mem);
    }

    const double outer = nodes_[0].weight * LeafSpacing / (2 * M_PI);
    const double minGap = maxDepth_ > 3 ? qMax(90.0, 3 * MinLevelGap / maxDepth_) : MinLevelGap; // deep trees: tighter rings
    levelGap_ = qMax(minGap, maxDepth_ > 0 ? outer / maxDepth_ : minGap);

    // Each node gets an angular wedge proportional to its weight; start at 12 o'clock.
    std::function<void(int, double, double)> place = [&](int index, double a0, double a1) {
        Node &n = nodes_[index];
        const double angle = (a0 + a1) / 2;
        n.to = n.depth == 0 ? QPointF(0, 0) : polar(n.depth * levelGap_, angle);
        double a = a0;
        for (int child : n.children) {
            const double span = (a1 - a0) * nodes_[child].weight / n.weight;
            place(child, a, a + span);
            a += span;
        }
    };
    place(0, -M_PI / 2, -M_PI / 2 + 2 * M_PI);

    for (Node &n : nodes_) {
        switch (n.kind) {
            case Kind::Root:     n.radius = 30; break;
            case Kind::Category: n.radius = 19; break;
            case Kind::App:      n.radius = 9 + 13 * std::sqrt(double(n.mem) / maxAppMem); break;
            case Kind::Process:
                n.radius = (byApp_ ? 4.5 : 6.5) + (byApp_ ? 9 : 12) * std::sqrt(double(n.mem) / maxProcMem);
                break;
        }
    }
}

QColor ProcessGraphView::colorOf(const Node &n) const {
    const ThemeColors &c = Theme::colors();
    switch (n.kind) {
        case Kind::Root:
            return c.accent;
        case Kind::Category:
            return n.type == "app" ? c.accent : n.type == "service" ? c.info
                 : n.type == "kernel" ? c.violet : c.muted;
        case Kind::App:
            return Theme::tagColor(n.label);
        case Kind::Process:
            if (byApp_ && n.parent >= 0 && nodes_[n.parent].kind == Kind::App) {
                return mix(Theme::tagColor(nodes_[n.parent].label), c.surface, 0.3);
            }
            return Theme::ownerColor(n.user); // By process: color = owner
    }
    return c.muted;
}

// ---------------------------------------------------------------- view

void ProcessGraphView::goHome(bool animate) {
    needHome_ = false;
    homed_ = true;
    // Frame nodes + their radial labels (label length is ~fixed on screen, so iterate).
    auto boundsAt = [this](double scale) {
        QRectF bounds;
        for (const Node &n : nodes_) {
            bounds |= QRectF(n.to - QPointF(n.radius, n.radius), QSizeF(2 * n.radius, 2 * n.radius));
            const double dist = std::hypot(n.to.x(), n.to.y());
            if (scale > 0 && dist > 0 && n.children.isEmpty() && n.kind != Kind::Root) {
                const double reach = n.radius + 10 + qMin<int>(n.label.size(), 24) * 6.2 / scale;
                bounds |= QRectF(n.to + n.to / dist * reach, QSizeF(1, 1));
            }
        }
        return bounds;
    };
    const double w = qMax(120.0, width() - 60.0);
    const double h = qMax(120.0, height() - 120.0); // top buttons + legend
    auto fit = [&](const QRectF &b) {
        return qBound(0.06, qMin(w / qMax(1.0, b.width()), h / qMax(1.0, b.height())), 1.4);
    };
    double scale = fit(boundsAt(0));
    for (int i = 0; i < 3; ++i) {
        scale = fit(boundsAt(scale));
    }
    const QPointF offset = QPointF(width() / 2.0, (height() - 60) / 2.0 + 10) - boundsAt(scale).center() * scale;
    if (animate) {
        animateViewTo(scale, offset);
    } else {
        scale_ = scale;
        offset_ = offset;
        update();
    }
}

void ProcessGraphView::animateViewTo(double scale, const QPointF &offset) {
    scaleFrom_ = scale_;
    offsetFrom_ = offset_;
    scaleTo_ = scale;
    offsetTo_ = offset;
    viewAnim_ = 0;
    viewStart_ = clock_.elapsed();
    updateTimer();
}

void ProcessGraphView::zoomAround(double factor, const QPointF &anchor) {
    viewAnim_ = 1;
    const QPointF world = toWorld(anchor);
    scale_ = qBound(0.06, scale_ * factor, 4.0);
    offset_ = anchor - world * scale_;
    update();
}

void ProcessGraphView::zoomAnimated(double factor) {
    const QPointF center(width() / 2.0, height() / 2.0);
    const double scale = qBound(0.06, scale_ * factor, 4.0);
    animateViewTo(scale, center - toWorld(center) * scale);
}

void ProcessGraphView::tick() {
    const qint64 now = clock_.elapsed();
    if (layoutAnim_ < 1) {
        layoutAnim_ = qMin(1.0, (now - layoutStart_) / double(LayoutAnimMs));
        const double e = easeOut(layoutAnim_);
        for (Node &n : nodes_) {
            n.at = lerp(n.from, n.to, e);
        }
    }
    if (viewAnim_ < 1) {
        viewAnim_ = qMin(1.0, (now - viewStart_) / double(ViewAnimMs));
        const double e = easeOut(viewAnim_);
        scale_ = scaleFrom_ + (scaleTo_ - scaleFrom_) * e;
        offset_ = lerp(offsetFrom_, offsetTo_, e);
    }
    update();
    updateTimer();
}

void ProcessGraphView::updateTimer() {
    const bool animating = layoutAnim_ < 1 || viewAnim_ < 1;
    if (!isVisible() || (!animating && !hasMotion_)) {
        frame_.stop();
        return;
    }
    frame_.setInterval(animating ? 16 : 50); // ambient glow/flow at 20 fps is enough
    if (!frame_.isActive()) {
        frame_.start();
    }
}

// ---------------------------------------------------------------- input

int ProcessGraphView::nodeAt(const QPointF &screen) const {
    const QPointF world = toWorld(screen);
    const double slack = 4 / scale_;
    for (int i = nodes_.size() - 1; i >= 0; --i) {
        if (QLineF(world, nodes_[i].at).length() <= nodes_[i].radius + slack) {
            return i;
        }
    }
    return -1;
}

void ProcessGraphView::updateHover(const QPointF &screen) {
    const int index = nodeAt(screen);
    if (index == hovered_) {
        return;
    }
    hovered_ = index;
    lit_.clear();
    if (index >= 0) {
        for (int i = index; i >= 0; i = nodes_[i].parent) {
            lit_.insert(i);
        }
        QVector<int> stack = nodes_[index].children;
        while (!stack.isEmpty()) {
            const int i = stack.takeLast();
            lit_.insert(i);
            stack += nodes_[i].children;
        }
    }
    setCursor(index >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void ProcessGraphView::toggleFold(int index) {
    if (index < 0 || index >= nodes_.size() || !nodes_[index].foldable || searching_) {
        return;
    }
    const QString key = nodes_[index].key;
    if (folded_.contains(key)) {
        folded_.remove(key);
    } else {
        folded_.insert(key);
    }
    rebuild();
}

void ProcessGraphView::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    pressed_ = true;
    dragging_ = false;
    pressPos_ = event->position();
    pressOffset_ = offset_;
    viewAnim_ = 1;
}

void ProcessGraphView::mouseMoveEvent(QMouseEvent *event) {
    mouse_ = event->position();
    if (pressed_ && (mouse_ - pressPos_).manhattanLength() > 4) {
        dragging_ = true;
        offset_ = pressOffset_ + (mouse_ - pressPos_);
        setCursor(Qt::ClosedHandCursor);
    } else if (!pressed_) {
        updateHover(mouse_);
    }
    update();
}

void ProcessGraphView::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const bool wasDrag = dragging_;
    pressed_ = dragging_ = false;
    setCursor(Qt::ArrowCursor);
    updateHover(event->position());
    if (swallowRelease_) { // the release that ends a double-click
        swallowRelease_ = false;
        return;
    }
    if (!wasDrag && hovered_ >= 0) {
        pendingClick_ = hovered_; // wait: maybe it's a double-click
        clickTimer_.start(QApplication::doubleClickInterval());
    }
}

void ProcessGraphView::mouseDoubleClickEvent(QMouseEvent *event) {
    clickTimer_.stop();
    swallowRelease_ = true;
    const int index = nodeAt(event->position());
    if (index < 0) {
        goHome(true);
    } else if (nodes_[index].kind == Kind::App || nodes_[index].kind == Kind::Process) {
        emit nodeActivated(nodes_[index].key);
    }
}

void ProcessGraphView::wheelEvent(QWheelEvent *event) {
    zoomAround(std::pow(1.0015, event->angleDelta().y()), event->position());
}

void ProcessGraphView::leaveEvent(QEvent *event) {
    hovered_ = -1;
    lit_.clear();
    update();
    QWidget::leaveEvent(event);
}

void ProcessGraphView::keyPressEvent(QKeyEvent *event) {
    switch (event->key()) {
        case Qt::Key_H:
        case Qt::Key_F:
        case Qt::Key_Home: goHome(true); break;
        case Qt::Key_Plus:
        case Qt::Key_Equal: zoomAnimated(1.4); break;
        case Qt::Key_Minus: zoomAnimated(1 / 1.4); break;
        default: QWidget::keyPressEvent(event);
    }
}

void ProcessGraphView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    int x = width() - 14;
    for (QToolButton *button : {zoomInBtn_, zoomOutBtn_, homeBtn_}) {
        button->adjustSize();
        x -= button->width();
        button->move(x, 14);
        x -= 6;
    }
    if (needHome_ && !nodes_.isEmpty()) {
        goHome(false);
    }
}

void ProcessGraphView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    updateTimer();
}

void ProcessGraphView::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    frame_.stop();
}

// ---------------------------------------------------------------- painting

void ProcessGraphView::paintEvent(QPaintEvent *) {
    const ThemeColors &c = Theme::colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clip;
    clip.addRoundedRect(card, 10, 10);
    p.fillPath(clip, c.surface);
    p.setClipPath(clip);

    p.save();
    p.translate(offset_);
    p.scale(scale_, scale_);
    paintGrid(p);
    paintRings(p);
    paintEdges(p);
    paintNodes(p);
    paintLabels(p);
    p.restore();

    if (searching_ && nodes_.size() <= 1) {
        QFont f = font();
        f.setPixelSize(14);
        p.setFont(f);
        p.setPen(c.muted);
        p.drawText(rect().adjusted(0, 90, 0, 0), Qt::AlignHCenter | Qt::AlignVCenter, "No processes match");
    }

    paintLegend(p);
    paintHoverCard(p);

    p.setClipping(false);
    p.setPen(QPen(c.border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(card, 10, 10);
}

void ProcessGraphView::paintGrid(QPainter &p) const {
    const QRectF world(toWorld(QPointF(0, 0)), toWorld(QPointF(width(), height())));
    double step = 32;
    while (step * scale_ < 22) {
        step *= 2;
    }
    QPolygonF dots;
    for (double x = std::floor(world.left() / step) * step; x <= world.right(); x += step) {
        for (double y = std::floor(world.top() / step) * step; y <= world.bottom(); y += step) {
            dots << QPointF(x, y);
        }
    }
    QPen pen(Theme::colors().border, 2.0);
    pen.setCosmetic(true);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.drawPoints(dots);
}

void ProcessGraphView::paintRings(QPainter &p) const {
    QPen pen(withAlpha(Theme::colors().border, 230), 1);
    pen.setCosmetic(true);
    pen.setDashPattern({3, 5});
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    for (int d = 1; d <= maxDepth_; ++d) {
        p.drawEllipse(QPointF(0, 0), d * levelGap_, d * levelGap_);
    }
}

void ProcessGraphView::paintEdges(QPainter &p) const {
    const ThemeColors &c = Theme::colors();
    const double t = clock_.elapsed() / 1000.0;
    const QColor base = mix(c.border, c.muted, Theme::isDark() ? 0.25 : 0.3);
    const bool hovering = hovered_ >= 0;

    for (int pass = 0; pass < 2; ++pass) { // lit edges on top
        for (int i = 1; i < nodes_.size(); ++i) {
            const Node &n = nodes_[i];
            const bool lit = hovering && lit_.contains(i) && lit_.contains(n.parent);
            if ((pass == 1) != lit) {
                continue;
            }
            const Heat heat = heatOf(n.subtreeCpu);
            const QPainterPath path = edgePath(nodes_[n.parent].at, n.at);
            double width = 1.2 + 2.4 * qMin(1.0, n.subtreeCpu / 40.0);
            QColor color = heat == Heat::Cool ? base : heatColor(n.subtreeCpu);
            if (lit) {
                color = heat == Heat::Cool ? c.accent : color;
                width += 1;
            } else if (hovering) {
                color = withAlpha(color, 45);
            }
            QPen pen(color, width, Qt::SolidLine, Qt::RoundCap);
            pen.setCosmetic(true);
            p.strokePath(path, pen);

            if (heat != Heat::Cool && (!hovering || lit)) { // CPU "flowing" outwards
                QPen flow(withAlpha(c.surface, 200), width * 0.6, Qt::CustomDashLine, Qt::RoundCap);
                flow.setCosmetic(true);
                flow.setDashPattern({1.2, 6});
                flow.setDashOffset(-t * 9);
                p.strokePath(path, flow);
            }
        }
    }
}

void ProcessGraphView::paintNodes(QPainter &p) const {
    const ThemeColors &c = Theme::colors();
    const double t = clock_.elapsed() / 1000.0;
    const bool hovering = hovered_ >= 0;

    for (int i = 0; i < nodes_.size(); ++i) {
        const Node &n = nodes_[i];
        const QPointF pt = n.at;
        const double r = n.radius;
        const QColor color = colorOf(n);
        p.setOpacity(hovering && !lit_.contains(i) ? 0.22 : 1.0);

        // Pulsing glow for hot processes/apps.
        if (n.kind != Kind::Root && n.kind != Kind::Category && heatOf(n.cpu) == Heat::Hot) {
            const double pulse = 0.5 + 0.5 * std::sin(t * 2 * M_PI / 1.6);
            const double halo = r + 10 + 9 * pulse;
            QRadialGradient glow(pt, halo);
            glow.setColorAt(0, withAlpha(c.hot, 120));
            glow.setColorAt(r / halo, withAlpha(c.hot, 80));
            glow.setColorAt(1, withAlpha(c.hot, 0));
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawEllipse(pt, halo, halo);
        }

        // Body.
        if (n.kind == Kind::Root) {
            QRadialGradient aura(pt, r * 2.2);
            aura.setColorAt(0, withAlpha(c.accent, 60));
            aura.setColorAt(1, withAlpha(c.accent, 0));
            p.setPen(Qt::NoPen);
            p.setBrush(aura);
            p.drawEllipse(pt, r * 2.2, r * 2.2);
            p.setBrush(c.surface);
            p.setPen(QPen(c.accent, 2));
            p.drawEllipse(pt, r, r);
            const double s = r * 1.15;
            p.drawPixmap(QRectF(pt.x() - s / 2, pt.y() - s / 2, s, s), logo_, logo_.rect());
        } else {
            p.setPen(QPen(c.surface, 2));
            p.setBrush(color);
            p.drawEllipse(pt, r, r);
        }

        // CPU ring: a gauge that fills clockwise from 12 o'clock.
        const double rr = r + 4.5;
        const QRectF ring(pt.x() - rr, pt.y() - rr, rr * 2, rr * 2);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c.border, 2.4));
        p.drawEllipse(ring);
        const double share = qBound(0.0, n.cpu / 100.0, 1.0);
        if (share > 0.004) {
            p.setPen(QPen(heatColor(n.cpu), 2.6, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(ring, 90 * 16, -int(qMax(8.0, share * 360) * 16));
        }

        // Initial letter on apps and categories.
        if ((n.kind == Kind::App || n.kind == Kind::Category) && r * scale_ >= 8) {
            QFont f = font();
            f.setPixelSize(qMax(6, int(r * 0.95)));
            f.setBold(true);
            p.setFont(f);
            p.setPen(color.lightnessF() > 0.62 ? QColor(24, 27, 32) : QColor(Qt::white));
            p.drawText(QRectF(pt.x() - r, pt.y() - r, 2 * r, 2 * r), Qt::AlignCenter, n.label.left(1).toUpper());
        }

        // "+N" badge on folded nodes.
        if (n.hidden > 0) {
            QFont f = font();
            f.setPixelSize(10);
            f.setBold(true);
            const QString text = "+" + QString::number(n.hidden);
            const double bw = QFontMetricsF(f).horizontalAdvance(text) + 10, bh = 15;
            const QRectF badge(pt.x() + r * 0.5, pt.y() - r * 0.6 - bh, bw, bh);
            p.setPen(QPen(c.surface, 1.5));
            p.setBrush(c.text);
            p.drawRoundedRect(badge, bh / 2, bh / 2);
            p.setFont(f);
            p.setPen(c.surface);
            p.drawText(badge, Qt::AlignCenter, text);
        }
    }
    p.setOpacity(1);
}

void ProcessGraphView::paintLabels(QPainter &p) const {
    const ThemeColors &c = Theme::colors();
    const bool hovering = hovered_ >= 0;
    // World-space fonts, but never smaller than ~10 px on screen.
    QFont leafFont = font();
    leafFont.setPixelSize(qMax(11, qRound(10.5 / scale_)));
    QFont innerFont = font();
    innerFont.setPixelSize(qMax(12, qRound(10.5 / scale_)));
    innerFont.setWeight(QFont::DemiBold);
    const int leafWidth = leafFont.pixelSize() * 14;
    const bool showLeaves = LeafSpacing * scale_ >= 12; // otherwise they'd overlap

    QVector<int> inner;
    for (int i = 0; i < nodes_.size(); ++i) {
        const Node &n = nodes_[i];
        const bool lit = hovering && lit_.contains(i);
        if (hovering && !lit) {
            continue; // keep the focus on the hovered branch
        }
        if (!n.children.isEmpty() || n.kind == Kind::Root) {
            inner.append(i);
            continue;
        }
        if (!showLeaves && !lit) {
            continue;
        }
        // Leaf: radial label pointing away from the center; flipped on the left half.
        const double angle = std::atan2(n.at.y(), n.at.x());
        const bool flip = std::cos(angle) < 0;
        const double gap = n.radius + 10;
        const double h = leafFont.pixelSize() * 1.6;
        p.save();
        p.translate(n.at);
        p.rotate(qRadiansToDegrees(angle) + (flip ? 180 : 0));
        p.setFont(leafFont);
        p.setPen(lit ? c.text : c.muted);
        const QString text = QFontMetrics(leafFont).elidedText(n.label, Qt::ElideRight, leafWidth);
        const QRectF box = flip ? QRectF(-gap - leafWidth, -h / 2, leafWidth, h) : QRectF(gap, -h / 2, leafWidth, h);
        p.drawText(box, (flip ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, text);
        p.restore();
    }

    // Inner nodes: pills under the circle, most important first, never overlapping.
    std::sort(inner.begin(), inner.end(), [this](int a, int b) {
        if ((a == hovered_) != (b == hovered_)) return a == hovered_;
        if (nodes_[a].depth != nodes_[b].depth) return nodes_[a].depth < nodes_[b].depth;
        return nodes_[a].subtreeCpu > nodes_[b].subtreeCpu;
    });
    if (scale_ < 0.2 && !hovering) {
        inner.resize(qMin<int>(inner.size(), 1)); // far away: only the root
    }
    const QFontMetricsF fm(innerFont);
    const double ph = innerFont.pixelSize() * 1.75;
    QVector<QRectF> taken;
    p.setFont(innerFont);
    for (int i : inner) {
        const Node &n = nodes_[i];
        QString text = QFontMetrics(innerFont).elidedText(n.label, Qt::ElideRight, innerFont.pixelSize() * 12);
        if (n.kind == Kind::Root) {
            text = QString("%1 · %2%").arg(text).arg(n.cpu, 0, 'f', 0);
        }
        const double tw = fm.horizontalAdvance(text);
        const QRectF pill(n.at.x() - tw / 2 - ph * 0.4, n.at.y() + n.radius + 9, tw + ph * 0.8, ph);
        const QRectF guard = pill.adjusted(-4, -2, 4, 2);
        if (std::any_of(taken.begin(), taken.end(), [&](const QRectF &r) { return r.intersects(guard); })) {
            continue;
        }
        taken.append(guard);
        p.setPen(QPen(c.border, 1));
        p.setBrush(withAlpha(c.surface, 235));
        p.drawRoundedRect(pill, ph / 2, ph / 2);
        p.setPen(c.text);
        p.drawText(pill, Qt::AlignCenter, text);
    }
}

void ProcessGraphView::paintLegend(QPainter &p) const {
    const ThemeColors &c = Theme::colors();
    QFont f = font();
    f.setPixelSize(11);
    p.setFont(f);
    const QFontMetricsF fm(f);

    const QString memText = "Size = memory";
    const QString cpuText = "Ring = CPU";
    const QString hotText = "Hot";
    const QString colorText = byApp_ ? "Color = app" : "Color = owner";
    const double gap = 18;
    const double w = 16 + 22 + fm.horizontalAdvance(memText) + gap + 18 + fm.horizontalAdvance(cpuText) + gap
                   + 16 + fm.horizontalAdvance(hotText) + gap + 26 + fm.horizontalAdvance(colorText) + 14;
    const QRectF box(14, height() - 14 - 30, w, 30);
    p.setPen(QPen(c.border, 1));
    p.setBrush(withAlpha(c.surface, 240));
    p.drawRoundedRect(box, 8, 8);

    double x = box.left() + 14;
    const double y = box.center().y();
    auto label = [&](const QString &text) {
        p.setPen(c.muted);
        p.drawText(QRectF(x, box.top(), fm.horizontalAdvance(text) + 2, box.height()), Qt::AlignVCenter, text);
        x += fm.horizontalAdvance(text) + gap;
    };

    p.setPen(Qt::NoPen);
    p.setBrush(c.muted);
    p.drawEllipse(QPointF(x + 3, y), 3, 3);
    p.drawEllipse(QPointF(x + 13, y), 5.5, 5.5);
    x += 24;
    label(memText);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(c.border, 2));
    p.drawEllipse(QPointF(x + 6, y), 5.5, 5.5);
    p.setPen(QPen(c.good, 2, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(x + 0.5, y - 5.5, 11, 11), 90 * 16, -200 * 16);
    x += 18;
    label(cpuText);

    QRadialGradient glow(QPointF(x + 5, y), 8);
    glow.setColorAt(0, c.hot);
    glow.setColorAt(0.5, withAlpha(c.hot, 120));
    glow.setColorAt(1, withAlpha(c.hot, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(QPointF(x + 5, y), 8, 8);
    x += 16;
    label(hotText);

    const QColor swatches[] = {c.accent, c.info, c.violet};
    for (int i = 0; i < 3; ++i) {
        p.setPen(QPen(c.surface, 1.5));
        p.setBrush(swatches[i]);
        p.drawEllipse(QPointF(x + 4 + i * 7, y), 4.5, 4.5);
    }
    x += 26;
    label(colorText);
}

void ProcessGraphView::paintHoverCard(QPainter &p) const {
    if (hovered_ < 0 || dragging_) {
        return;
    }
    const ThemeColors &c = Theme::colors();
    const Node &n = nodes_[hovered_];

    QString subtitle;
    switch (n.kind) {
        case Kind::Process:  subtitle = QString("PID %1  ·  %2").arg(n.pid).arg(n.user); break;
        case Kind::App:      subtitle = QString("%1 processes  ·  %2").arg(n.count).arg(n.type); break;
        case Kind::Category:
        case Kind::Root:     subtitle = QString("%1 processes").arg(n.count); break;
    }

    struct Row { QString name, value; QColor color; bool bold; };
    QVector<Row> rows = {
        {"CPU", QString::number(n.cpu, 'f', 1) + "%",
         heatOf(n.cpu) == Heat::Cool ? c.text : heatColor(n.cpu), heatOf(n.cpu) != Heat::Cool},
        {"Memory", formatBytes(n.mem), c.text, false},
        {"Threads", QString::number(n.threads), c.text, false},
    };
    if (n.kind == Kind::Process) {
        rows.append({"State", stateName(n.state), c.text, false});
    }
    QStringList hints;
    if (n.foldable && !searching_) {
        hints << (n.hidden ? QString("Click to expand  ·  %1 hidden").arg(n.hidden) : QString("Click to fold"));
    }
    if (n.kind == Kind::App || n.kind == Kind::Process) {
        hints << "Double-click for details";
    }

    QFont title = font();
    title.setPixelSize(13);
    title.setWeight(QFont::DemiBold);
    QFont body = font();
    body.setPixelSize(12);
    QFont small = font();
    small.setPixelSize(11);

    const double w = 236, pad = 14, rowH = 21;
    const double h = pad + 20 + 17 + 11 + rows.size() * rowH + (hints.isEmpty() ? 0 : 6 + hints.size() * 16) + pad - 2;
    QPointF at = mouse_ + QPointF(18, 18);
    if (at.x() + w > width() - 10) at.setX(mouse_.x() - 18 - w);
    if (at.y() + h > height() - 10) at.setY(mouse_.y() - 18 - h);
    const QRectF box(at, QSizeF(w, h));

    p.setPen(Qt::NoPen);
    for (int i = 8; i >= 1; --i) { // soft shadow
        p.setBrush(QColor(0, 0, 0, Theme::isDark() ? 16 : 7));
        p.drawRoundedRect(box.adjusted(-i, -i + 3, i, i + 3), 10 + i, 10 + i);
    }
    p.setBrush(c.surface);
    p.setPen(QPen(c.border, 1));
    p.drawRoundedRect(box, 10, 10);

    double y = box.top() + pad;
    const double left = box.left() + pad, inner = w - 2 * pad;
    p.setPen(QPen(c.surface, 1.5));
    p.setBrush(colorOf(n));
    p.drawEllipse(QPointF(left + 5, y + 10), 5, 5);
    p.setFont(title);
    p.setPen(c.text);
    p.drawText(QRectF(left + 16, y, inner - 16, 20), Qt::AlignVCenter,
               QFontMetrics(title).elidedText(n.label, Qt::ElideRight, int(inner - 16)));
    y += 20;
    p.setFont(small);
    p.setPen(c.muted);
    p.drawText(QRectF(left, y, inner, 17), Qt::AlignVCenter, subtitle);
    y += 17 + 5;
    p.setPen(QPen(c.border, 1));
    p.drawLine(QPointF(left, y), QPointF(box.right() - pad, y));
    y += 6;

    for (const Row &row : rows) {
        QFont valueFont = body;
        valueFont.setBold(row.bold);
        p.setFont(body);
        p.setPen(c.muted);
        p.drawText(QRectF(left, y, inner, rowH), Qt::AlignVCenter | Qt::AlignLeft, row.name);
        p.setFont(valueFont);
        p.setPen(row.color);
        p.drawText(QRectF(left, y, inner, rowH), Qt::AlignVCenter | Qt::AlignRight, row.value);
        y += rowH;
    }
    if (!hints.isEmpty()) {
        y += 6;
        p.setFont(small);
        p.setPen(c.muted);
        for (const QString &hint : hints) {
            p.drawText(QRectF(left, y, inner, 16), Qt::AlignVCenter, hint);
            y += 16;
        }
    }
}
