#include "performance/LineChart.h"

#include "performance/SystemStats.h"
#include "shared/Theme.h"

#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>

namespace {

QColor withAlpha(QColor color, double alpha) {
    color.setAlphaF(alpha);
    return color;
}

} // namespace

LineChart::LineChart(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void LineChart::setScale(Scale scale) {
    scale_ = scale;
    update();
}

void LineChart::setCompact(bool compact) {
    compact_ = compact;
    setMouseTracking(!compact);
    updateGeometry();
    update();
}

void LineChart::setTitle(const QString &title) {
    title_ = title;
    update();
}

void LineChart::setSeries(const QVector<Series> &series) {
    series_ = series;
    QStringList parts;
    for (const Series &s : series_) {
        if (!s.values.isEmpty()) {
            parts << (s.name.isEmpty() ? title_ : s.name) + " " + formatValue(s.values.last());
        }
    }
    setAccessibleDescription(parts.join(", "));
    update();
}

QSize LineChart::sizeHint() const {
    return compact_ ? QSize(120, 56) : QSize(420, 170);
}

QSize LineChart::minimumSizeHint() const {
    return compact_ ? QSize(64, 40) : QSize(180, 90);
}

QFont LineChart::labelFont() const {
    QFont f = font();
    f.setPixelSize(11);
    return f;
}

QRectF LineChart::plotRect() const {
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (compact_) {
        return r.adjusted(1, 18, -1, -1); // title row on top
    }
    const QFontMetricsF fm(labelFont());
    const double labelWidth = qMax(fm.horizontalAdvance("100%"), fm.horizontalAdvance(axisLabel(axisMax()))) + 10;
    return r.adjusted(0, 8, -labelWidth, -(fm.height() + 6));
}

double LineChart::axisMax() const {
    if (scale_ == Scale::Percent) {
        return 100.0;
    }
    double peak = 0.0;
    for (const Series &s : series_) {
        for (double v : s.values) {
            peak = qMax(peak, v);
        }
    }
    double step = 256.0 * 1024; // 256 KB/s, 1 MB/s, 4 MB/s, 16 MB/s, ...
    while (peak > step * 0.9 && step < 1e13) {
        step *= 4;
    }
    return step;
}

QString LineChart::formatValue(double value) const {
    return scale_ == Scale::Percent ? QString::number(qRound(value)) + "%" : formatRate(value);
}

QString LineChart::axisLabel(double value) const {
    QString text = formatValue(value);
    text.replace(".0 ", " ");
    return text;
}

void LineChart::paintEvent(QPaintEvent *) {
    const ThemeColors &c = Theme::colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setFont(labelFont());
    const QFontMetricsF fm(labelFont());

    const QRectF plot = plotRect();
    const double max = axisMax();
    const double step = plot.width() / qMax(1, capacity_ - 1);
    auto xAt = [&](int back) { return plot.right() - back * step; };
    auto yAt = [&](double v) { return plot.bottom() - qBound(0.0, v / max, 1.0) * plot.height(); };

    if (compact_) {
        p.setPen(QPen(c.border, 1));
        p.setBrush(c.surfaceAlt);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
    }

    // Grid: quarters (halves in compact tiles); the baseline is solid.
    const int lines = compact_ ? 2 : 4;
    for (int i = 0; i <= lines; ++i) {
        const double y = plot.top() + plot.height() * i / lines;
        p.setPen(QPen(i == lines ? c.border : withAlpha(c.border, 0.6), 1));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }

    if (!compact_) {
        p.setPen(c.muted);
        const double labelX = plot.right() + 8;
        for (double fraction : {1.0, 0.5, 0.0}) {
            const double y = plot.bottom() - fraction * plot.height();
            p.drawText(QRectF(labelX, y - fm.height(), width() - labelX, fm.height() * 2),
                       Qt::AlignLeft | Qt::AlignVCenter, axisLabel(max * fraction));
        }
        const QRectF timeRow(plot.left(), plot.bottom() + 3, plot.width(), fm.height() + 2);
        p.drawText(timeRow, Qt::AlignLeft | Qt::AlignVCenter, QString("%1 s ago").arg(capacity_));
        p.drawText(timeRow, Qt::AlignRight | Qt::AlignVCenter, "now");
    }

    // Series: filled area + line. The first series is drawn last so it stays on top.
    for (int si = int(series_.size()) - 1; si >= 0; --si) {
        const Series &s = series_[si];
        const int n = qMin(int(s.values.size()), capacity_);
        if (n < 2) {
            continue;
        }
        QPainterPath line;
        for (int i = 0; i < n; ++i) {
            const QPointF point(xAt(n - 1 - i), yAt(s.values[s.values.size() - n + i]));
            if (i == 0) {
                line.moveTo(point);
            } else {
                line.lineTo(point);
            }
        }
        QPainterPath area = line;
        area.lineTo(xAt(0), plot.bottom());
        area.lineTo(xAt(n - 1), plot.bottom());
        area.closeSubpath();

        QLinearGradient fill(plot.topLeft(), plot.bottomLeft());
        fill.setColorAt(0, withAlpha(s.color, 0.22));
        fill.setColorAt(1, withAlpha(s.color, 0.02));
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawPath(area);
        p.setPen(QPen(s.color, compact_ ? 1.3 : 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(line);
    }

    if (compact_) {
        const QRectF titleRow = QRectF(rect()).adjusted(7, 3, -7, 0);
        p.setPen(c.muted);
        p.drawText(titleRow, Qt::AlignLeft | Qt::AlignTop, title_);
        if (!series_.isEmpty() && !series_.first().values.isEmpty()) {
            p.setPen(c.text);
            p.drawText(titleRow, Qt::AlignRight | Qt::AlignTop, formatValue(series_.first().values.last()));
        }
        return;
    }

    // Legend (only needed when there is more than one line): colour square + name.
    if (series_.size() > 1) {
        double x = plot.left() + 6;
        for (const Series &s : series_) {
            const QRectF box(x, plot.top() + 4, fm.horizontalAdvance(s.name) + 22, fm.height() + 4);
            p.setPen(Qt::NoPen);
            p.setBrush(withAlpha(c.surface, 0.85));
            p.drawRoundedRect(box, 4, 4);
            p.setBrush(s.color);
            p.drawRoundedRect(QRectF(box.left() + 4, box.center().y() - 4, 8, 8), 2, 2);
            p.setPen(c.muted);
            p.drawText(box.adjusted(16, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, s.name);
            x = box.right() + 6;
        }
    }

    // Hover: guide line, dots and a small value box.
    if (hover_ >= 0) {
        const double x = xAt(hover_);
        p.setPen(QPen(withAlpha(c.muted, 0.7), 1, Qt::DashLine));
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));

        QStringList rows{hover_ == 0 ? QString("now") : QString("%1 s ago").arg(hover_)};
        for (const Series &s : series_) {
            if (hover_ >= s.values.size()) {
                continue;
            }
            const double v = s.values[s.values.size() - 1 - hover_];
            p.setPen(QPen(c.surface, 1.5));
            p.setBrush(s.color);
            p.drawEllipse(QPointF(x, yAt(v)), 3.5, 3.5);
            rows << (s.name.isEmpty() ? formatValue(v) : s.name + "   " + formatValue(v));
        }
        double textWidth = 0;
        for (const QString &row : rows) {
            textWidth = qMax(textWidth, fm.horizontalAdvance(row));
        }
        QRectF box(0, plot.top() + 4, textWidth + 18, rows.size() * fm.height() + 10);
        box.moveLeft(x + 12 + box.width() > plot.right() ? x - 12 - box.width() : x + 12);
        p.setPen(QPen(c.border, 1));
        p.setBrush(c.surface);
        p.drawRoundedRect(box, 6, 6);
        for (int i = 0; i < rows.size(); ++i) {
            p.setPen(i == 0 ? c.muted : c.text);
            p.drawText(QRectF(box.left() + 9, box.top() + 5 + i * fm.height(), textWidth + 2, fm.height()),
                       Qt::AlignLeft | Qt::AlignVCenter, rows[i]);
        }
    }
}

void LineChart::mouseMoveEvent(QMouseEvent *event) {
    if (compact_) {
        return;
    }
    const QRectF plot = plotRect();
    const double step = plot.width() / qMax(1, capacity_ - 1);
    int longest = 0;
    for (const Series &s : series_) {
        longest = qMax(longest, int(s.values.size()));
    }
    const int back = qRound((plot.right() - event->position().x()) / step);
    const bool inside = event->position().y() >= plot.top() && event->position().y() <= plot.bottom();
    const int hover = (inside && back >= 0 && back < qMin(longest, capacity_)) ? back : -1;
    if (hover != hover_) {
        hover_ = hover;
        update();
    }
}

void LineChart::leaveEvent(QEvent *) {
    hover_ = -1;
    update();
}
