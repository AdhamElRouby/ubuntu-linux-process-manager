#include "performance/StatsBar.h"

#include "performance/SystemStats.h"
#include "shared/Theme.h"

#include <QHelpEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QtMath>

namespace {

constexpr int InnerGap = 7;      // caption -> graphic -> value
constexpr int ChipGap = 22;      // between chips (divider in the middle)
constexpr int GraphicWidth = 44;
constexpr int SparkSamples = 30; // last 30 seconds

enum Chip { Cpu, Mem, Load, Tasks, ChipCount };

struct ChipSpec {
    const char *caption;
    bool graphic;
    const char *widest; // reserves room so the layout doesn't jump as numbers change
};

const ChipSpec Specs[ChipCount] = {
    {"CPU", true, "100%"},
    {"MEM", true, "88.8 / 88.8 GB"},
    {"LOAD", false, "88.88"},
    {"TASKS", false, "8,888"},
};

QFont captionFont(QFont f) {
    f.setPixelSize(11);
    f.setWeight(QFont::DemiBold);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);
    return f;
}

QFont valueFont(QFont f) {
    f.setPixelSize(13);
    f.setWeight(QFont::DemiBold);
    return f;
}

QColor levelColor(double percent) {
    const ThemeColors &c = Theme::colors();
    if (percent >= 90) return c.hot;
    if (percent >= 75) return c.warm;
    return c.accent;
}

} // namespace

StatsBar::StatsBar(SystemStats *stats, QWidget *parent) : QWidget(parent), stats_(stats) {
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    setAccessibleName("System summary");
    connect(stats_, &SystemStats::updated, this, [this] {
        setAccessibleDescription(QString("CPU %1, memory %2, load %3, %4 processes")
                                     .arg(valueText(Cpu), valueText(Mem), valueText(Load), valueText(Tasks)));
        update();
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

QVector<QRectF> StatsBar::chipRects() const {
    const QFontMetricsF cap(captionFont(font()));
    const QFontMetricsF val(valueFont(font()));
    QVector<QRectF> rects;
    double x = 0;
    for (const ChipSpec &spec : Specs) {
        const double w = cap.horizontalAdvance(spec.caption) + InnerGap +
                         (spec.graphic ? GraphicWidth + InnerGap : 0) + val.horizontalAdvance(spec.widest);
        rects.append(QRectF(x, 0, w, height()));
        x += w + ChipGap;
    }
    return rects;
}

QSize StatsBar::sizeHint() const {
    return QSize(qCeil(chipRects().last().right()) + 2, 36);
}

QString StatsBar::valueText(int chip) const {
    const SystemSnapshot &s = stats_->latest();
    if (s.memTotal == 0) {
        return QString::fromUtf8("—"); // nothing sampled yet
    }
    switch (chip) {
        case Cpu:   return QString::number(qRound(s.cpu)) + "%";
        case Mem:   return formatGB(s.memUsed) + " / " + formatGB(s.memTotal) + " GB";
        case Load:  return QString::number(s.load1, 'f', 2);
        case Tasks: return QLocale().toString(s.processes);
        default:    return {};
    }
}

QString StatsBar::tooltipText(int chip) const {
    const SystemSnapshot &s = stats_->latest();
    const QLocale locale;
    switch (chip) {
        case Cpu:
            return QString("CPU: %1% busy across %2 cores\nClick to open the Performance tab")
                .arg(qRound(s.cpu)).arg(s.cores.size());
        case Mem:
            return QString("Memory: %1 GB used of %2 GB (%3%)\nSwap: %4")
                .arg(formatGB(s.memUsed), formatGB(s.memTotal))
                .arg(qRound(s.memPercent()))
                .arg(s.swapTotal == 0  ? QString("none")
                     : s.swapUsed == 0 ? formatGB(s.swapTotal) + " GB, unused"
                                       : formatGB(s.swapUsed) + " GB used of " + formatGB(s.swapTotal) + " GB");
        case Load:
            return QString("Load average (1 / 5 / 15 min): %1 / %2 / %3\n"
                           "Tasks running or waiting for a CPU. This machine has %4 cores.")
                .arg(s.load1, 0, 'f', 2).arg(s.load5, 0, 'f', 2).arg(s.load15, 0, 'f', 2).arg(s.cores.size());
        case Tasks:
            return QString("%1 processes  ·  %2 threads  ·  %3 running")
                .arg(locale.toString(s.processes), locale.toString(s.threads), locale.toString(s.running));
        default:
            return {};
    }
}

void StatsBar::paintEvent(QPaintEvent *) {
    const ThemeColors &c = Theme::colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), c.window); // hides the tab-bar base line QTabWidget draws under corner widgets
    const QFont capFont = captionFont(font());
    const QFont valFont = valueFont(font());
    const QFontMetricsF cap(capFont);
    const QVector<QRectF> rects = chipRects();
    const double h = height();

    for (int i = 0; i < ChipCount; ++i) {
        const QRectF r = rects[i];
        double x = r.left();

        p.setFont(capFont);
        p.setPen(c.muted);
        const double capWidth = cap.horizontalAdvance(Specs[i].caption);
        p.drawText(QRectF(x, 0, capWidth + 2, h), Qt::AlignLeft | Qt::AlignVCenter, Specs[i].caption);
        x += capWidth + InnerGap;

        if (Specs[i].graphic) {
            const QRectF area(x, 0, GraphicWidth, h);
            if (i == Cpu) {
                drawSparkline(p, area);
            } else {
                drawMeter(p, area, stats_->latest().memPercent());
            }
            x += GraphicWidth + InnerGap;
        }

        p.setFont(valFont);
        p.setPen(c.text);
        p.drawText(QRectF(x, 0, r.right() - x + 2, h), Qt::AlignLeft | Qt::AlignVCenter, valueText(i));

        if (i + 1 < ChipCount) {
            const double divider = r.right() + ChipGap / 2.0;
            p.setPen(QPen(c.border, 1));
            p.drawLine(QPointF(divider, h * 0.32), QPointF(divider, h * 0.68));
        }
    }
}

void StatsBar::drawSparkline(QPainter &p, const QRectF &area) const {
    const QRectF r(area.left(), area.center().y() - 8, area.width(), 16);
    const QVector<SystemSnapshot> &history = stats_->history();
    const int n = qMin(int(history.size()), SparkSamples);

    p.setPen(QPen(Theme::colors().border, 1));
    p.drawLine(r.bottomLeft(), r.bottomRight());
    if (n < 2) {
        return;
    }
    const double step = r.width() / (SparkSamples - 1);
    QPainterPath line;
    for (int i = 0; i < n; ++i) {
        const double v = history[history.size() - n + i].cpu;
        const QPointF point(r.right() - (n - 1 - i) * step, r.bottom() - qBound(0.0, v / 100.0, 1.0) * r.height());
        if (i == 0) {
            line.moveTo(point);
        } else {
            line.lineTo(point);
        }
    }
    QPainterPath area2 = line;
    area2.lineTo(r.right(), r.bottom());
    area2.lineTo(r.right() - (n - 1) * step, r.bottom());
    area2.closeSubpath();

    const QColor color = levelColor(stats_->latest().cpu);
    QColor fill = color;
    fill.setAlphaF(0.18);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawPath(area2);
    p.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(line);
}

void StatsBar::drawMeter(QPainter &p, const QRectF &area, double percent) const {
    const QRectF track(area.left(), area.center().y() - 3, area.width(), 6);
    p.setPen(Qt::NoPen);
    p.setBrush(Theme::colors().border);
    p.drawRoundedRect(track, 3, 3);
    if (percent > 0) {
        QRectF fill = track;
        fill.setWidth(qMax(6.0, track.width() * qBound(0.0, percent / 100.0, 1.0)));
        p.setBrush(levelColor(percent));
        p.drawRoundedRect(fill, 3, 3);
    }
}

bool StatsBar::event(QEvent *event) {
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        const QVector<QRectF> rects = chipRects();
        for (int i = 0; i < rects.size(); ++i) {
            const QRectF hit = rects[i].adjusted(-ChipGap / 2.0, 0, ChipGap / 2.0, 0);
            if (hit.contains(help->pos())) {
                QToolTip::showText(help->globalPos(), tooltipText(i), this, hit.toAlignedRect());
                return true;
            }
        }
        QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

void StatsBar::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QWidget::mousePressEvent(event);
}
