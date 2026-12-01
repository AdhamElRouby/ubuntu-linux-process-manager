#include "performance/PerformanceTab.h"

#include "performance/LineChart.h"
#include "performance/SystemStats.h"
#include "processes/ProcessTree.h" // formatBytes, same "450 MB" style as the Processes tab
#include "shared/Theme.h"

#include <QButtonGroup>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

// Up to five processes, each with a usage bar under its row.
class TopList : public QWidget {
public:
    enum class Kind { Cpu, Memory };

    explicit TopList(Kind kind, QWidget *parent = nullptr) : QWidget(parent), kind_(kind) {
        connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    }

    void setRows(const QVector<ProcessUsage> &rows, qint64 memTotal) {
        rows_ = rows;
        memTotal_ = memTotal;
        update();
    }

    QSize sizeHint() const override { return {320, RowHeight * 5}; }
    QSize minimumSizeHint() const override { return {200, RowHeight * 5}; }

protected:
    void paintEvent(QPaintEvent *) override {
        const ThemeColors &c = Theme::colors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (rows_.isEmpty()) {
            p.setPen(c.muted);
            p.drawText(rect(), Qt::AlignCenter, kind_ == Kind::Cpu ? "Nothing is using the CPU" : "No data yet");
            return;
        }
        const QFont nameFont = font();
        QFont pidFont = font();
        pidFont.setPixelSize(11);
        const QFontMetrics nameMetrics(nameFont);
        const QFontMetrics pidMetrics(pidFont);
        const QColor barColor = kind_ == Kind::Cpu ? c.accent : c.violet;

        for (int i = 0; i < rows_.size(); ++i) {
            const ProcessUsage &u = rows_[i];
            const QRectF row(0, i * RowHeight, width(), RowHeight);
            const QRectF textRow = row.adjusted(0, 0, 0, -7);
            const QString value = kind_ == Kind::Cpu ? QString::number(u.cpu, 'f', 1) + "%" : formatBytes(u.mem);
            const QString pid = QString("PID %1").arg(u.pid);
            const double fraction = kind_ == Kind::Cpu ? u.cpu / 100.0
                                                       : (memTotal_ > 0 ? double(u.mem) / double(memTotal_) : 0.0);

            p.setFont(nameFont);
            p.setPen(c.text);
            p.drawText(textRow, Qt::AlignRight | Qt::AlignVCenter, value);
            const int room = width() - nameMetrics.horizontalAdvance(value) - pidMetrics.horizontalAdvance(pid) - 28;
            const QString name = nameMetrics.elidedText(u.name, Qt::ElideRight, qMax(40, room));
            p.drawText(textRow, Qt::AlignLeft | Qt::AlignVCenter, name);
            p.setFont(pidFont);
            p.setPen(c.muted);
            p.drawText(textRow.adjusted(nameMetrics.horizontalAdvance(name) + 8, 0, 0, 0),
                       Qt::AlignLeft | Qt::AlignVCenter, pid);

            const QRectF track(0, row.bottom() - 6, width(), 3);
            p.setPen(Qt::NoPen);
            p.setBrush(c.border);
            p.drawRoundedRect(track, 1.5, 1.5);
            QRectF fill = track;
            fill.setWidth(qMax(3.0, track.width() * qBound(0.0, fraction, 1.0)));
            p.setBrush(barColor);
            p.drawRoundedRect(fill, 1.5, 1.5);
        }
    }

private:
    static constexpr int RowHeight = 27;
    Kind kind_;
    QVector<ProcessUsage> rows_;
    qint64 memTotal_ = 0;
};

namespace {

struct Card {
    QFrame *frame = nullptr;
    QVBoxLayout *layout = nullptr;
    QHBoxLayout *header = nullptr;
    QLabel *value = nullptr;
    QLabel *detail = nullptr;
};

Card makeCard(const QString &title, QWidget *parent) {
    Card card;
    card.frame = new QFrame(parent);
    card.frame->setObjectName("perfCard");
    card.layout = new QVBoxLayout(card.frame);
    card.layout->setContentsMargins(16, 12, 16, 12);
    card.layout->setSpacing(2);

    card.header = new QHBoxLayout;
    auto *titleLabel = new QLabel(title.toUpper(), card.frame);
    titleLabel->setObjectName("cardTitle");
    card.header->addWidget(titleLabel);
    card.header->addStretch();
    card.layout->addLayout(card.header);

    card.value = new QLabel(QString::fromUtf8("—"), card.frame);
    card.value->setObjectName("cardValue");
    card.detail = new QLabel(card.frame);
    card.detail->setObjectName("cardDetail");
    card.layout->addWidget(card.value);
    card.layout->addWidget(card.detail);
    card.layout->addSpacing(8);
    return card;
}

QPushButton *segment(const QString &text, const char *side, QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("segment", side);
    return button;
}

LineChart *makeChart(LineChart::Scale scale, const QString &name, QWidget *parent) {
    auto *chart = new LineChart(parent);
    chart->setScale(scale);
    chart->setAccessibleName(name + ", last 60 seconds");
    return chart;
}

} // namespace

PerformanceTab::PerformanceTab(SystemStats *stats, QWidget *parent) : QWidget(parent), stats_(stats) {
    // CPU card: total chart or one small tile per core.
    Card cpu = makeCard("CPU", this);
    auto *totalButton = segment("Total", "left", cpu.frame);
    auto *coresButton = segment("Per core", "right", cpu.frame);
    totalButton->setChecked(true);
    auto *group = new QButtonGroup(this);
    group->addButton(totalButton);
    group->addButton(coresButton);
    auto *segments = new QHBoxLayout;
    segments->setSpacing(0);
    segments->addWidget(totalButton);
    segments->addWidget(coresButton);
    cpu.header->addLayout(segments);

    cpuChart_ = makeChart(LineChart::Scale::Percent, "CPU usage", cpu.frame);
    coreGrid_ = new QWidget(cpu.frame);
    coreLayout_ = new QGridLayout(coreGrid_);
    coreLayout_->setContentsMargins(0, 0, 0, 0);
    coreLayout_->setSpacing(6);
    cpuStack_ = new QStackedWidget(cpu.frame);
    cpuStack_->addWidget(cpuChart_);
    cpuStack_->addWidget(coreGrid_);
    cpu.layout->addWidget(cpuStack_, 1);
    cpuValue_ = cpu.value;
    cpuDetail_ = cpu.detail;
    connect(coresButton, &QPushButton::toggled, this, [this](bool perCore) {
        cpuStack_->setCurrentWidget(perCore ? coreGrid_ : static_cast<QWidget *>(cpuChart_));
        refresh();
    });

    Card mem = makeCard("Memory", this);
    memChart_ = makeChart(LineChart::Scale::Percent, "Memory and swap usage", mem.frame);
    mem.layout->addWidget(memChart_, 1);
    memValue_ = mem.value;
    memDetail_ = mem.detail;

    Card disk = makeCard("Disk", this);
    diskChart_ = makeChart(LineChart::Scale::Rate, "Disk read and write", disk.frame);
    disk.layout->addWidget(diskChart_, 1);
    diskValue_ = disk.value;
    diskDetail_ = disk.detail;

    Card net = makeCard("Network", this);
    netChart_ = makeChart(LineChart::Scale::Rate, "Network download and upload", net.frame);
    net.layout->addWidget(netChart_, 1);
    netValue_ = net.value;
    netDetail_ = net.detail;

    // Top consumers: two columns in one card.
    auto *topFrame = new QFrame(this);
    topFrame->setObjectName("perfCard");
    auto *topLayout = new QHBoxLayout(topFrame);
    topLayout->setContentsMargins(16, 12, 16, 8);
    topLayout->setSpacing(32);
    topCpu_ = new TopList(TopList::Kind::Cpu, topFrame);
    topMem_ = new TopList(TopList::Kind::Memory, topFrame);
    auto addColumn = [topFrame, topLayout](const QString &title, TopList *list) {
        auto *column = new QVBoxLayout;
        column->setSpacing(8);
        auto *label = new QLabel(title.toUpper(), topFrame);
        label->setObjectName("cardTitle");
        column->addWidget(label);
        column->addWidget(list);
        topLayout->addLayout(column, 1);
    };
    addColumn("Top CPU", topCpu_);
    addColumn("Top memory", topMem_);

    auto *grid = new QGridLayout;
    grid->setSpacing(12);
    grid->addWidget(cpu.frame, 0, 0);
    grid->addWidget(mem.frame, 0, 1);
    grid->addWidget(disk.frame, 1, 0);
    grid->addWidget(net.frame, 1, 1);
    for (int i = 0; i < 2; ++i) {
        grid->setRowStretch(i, 1);
        grid->setColumnStretch(i, 1);
    }

    auto *status = new QLabel("Last 60 seconds  ·  updates every second  ·  process CPU is % of the whole machine", this);
    status->setObjectName("status");

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 12);
    layout->setSpacing(12);
    layout->addLayout(grid, 1);
    layout->addWidget(topFrame);
    layout->addWidget(status);

    connect(stats_, &SystemStats::updated, this, &PerformanceTab::refresh);
    connect(&Theme::instance(), &Theme::changed, this, &PerformanceTab::applyTheme);
    applyTheme();
}

void PerformanceTab::applyTheme() {
    const ThemeColors &c = Theme::colors();
    setStyleSheet(QString("QFrame#perfCard { background: %1; border: 1px solid %2; border-radius: 10px; }"
                          "QLabel#cardTitle { color: %3; font-size: 11px; font-weight: 700; }"
                          "QLabel#cardValue { color: %4; font-size: 22px; font-weight: 600; }"
                          "QLabel#cardDetail { color: %3; }")
                      .arg(c.surface.name(), c.border.name(), c.muted.name(), c.text.name()));
    refresh(); // series colours come from the theme
}

void PerformanceTab::rebuildCoreCharts(int cores) {
    qDeleteAll(coreCharts_);
    coreCharts_.clear();
    const int columns = cores <= 4 ? qMax(1, cores) : cores <= 8 ? 4 : cores <= 24 ? 6 : 8;
    for (int i = 0; i < cores; ++i) {
        auto *chart = new LineChart(coreGrid_);
        chart->setCompact(true);
        chart->setTitle(QString("CPU %1").arg(i));
        chart->setAccessibleName(QString("CPU core %1").arg(i));
        coreLayout_->addWidget(chart, i / columns, i % columns);
        coreCharts_.append(chart);
    }
}

void PerformanceTab::refresh() {
    const QVector<SystemSnapshot> &history = stats_->history();
    const SystemSnapshot &s = stats_->latest();
    const ThemeColors &c = Theme::colors();

    QVector<double> cpu, mem, swap, read, write, down, up;
    for (const SystemSnapshot &h : history) {
        cpu << h.cpu;
        mem << h.memPercent();
        swap << h.swapPercent();
        read << h.diskRead;
        write << h.diskWrite;
        down << h.netDown;
        up << h.netUp;
    }

    cpuChart_->setSeries({{"CPU", c.accent, cpu}});
    QVector<LineChart::Series> memSeries{{"Memory", c.violet, mem}};
    if (s.swapTotal > 0) {
        memSeries.append({"Swap", c.rose, swap});
    }
    memChart_->setSeries(memSeries);
    diskChart_->setSeries({{"Read", c.info, read}, {"Write", c.warm, write}});
    netChart_->setSeries({{"Down", c.good, down}, {"Up", c.rose, up}});

    if (s.memTotal > 0) {
        cpuValue_->setText(QString("%1%").arg(qRound(s.cpu)));
        cpuDetail_->setText(QString("%1 cores  ·  load %2 / %3 / %4  ·  %5 running")
                                .arg(s.cores.size())
                                .arg(s.load1, 0, 'f', 2)
                                .arg(s.load5, 0, 'f', 2)
                                .arg(s.load15, 0, 'f', 2)
                                .arg(s.running));
        memValue_->setText(QString("%1 of %2 GB").arg(formatGB(s.memUsed), formatGB(s.memTotal)));
        QString swap = "no swap";
        if (s.swapTotal > 0) {
            swap = s.swapUsed > 0 ? QString("swap %1 of %2 GB").arg(formatGB(s.swapUsed), formatGB(s.swapTotal))
                                  : QString("swap %1 GB, unused").arg(formatGB(s.swapTotal));
        }
        memDetail_->setText(QString("%1% used  ·  %2").arg(qRound(s.memPercent())).arg(swap));
        diskValue_->setText(formatRate(s.diskRead + s.diskWrite));
        diskDetail_->setText(QString("Read %1  ·  Write %2").arg(formatRate(s.diskRead), formatRate(s.diskWrite)));
        netValue_->setText(formatRate(s.netDown + s.netUp));
        netDetail_->setText(QString("Down %1  ·  Up %2").arg(formatRate(s.netDown), formatRate(s.netUp)));
    }

    if (cpuStack_->currentWidget() == coreGrid_) {
        const int cores = int(s.cores.size());
        if (coreCharts_.size() != cores) {
            rebuildCoreCharts(cores);
        }
        for (int i = 0; i < cores; ++i) {
            QVector<double> values;
            values.reserve(history.size());
            for (const SystemSnapshot &h : history) {
                values << (i < h.cores.size() ? h.cores[i] : 0.0);
            }
            coreCharts_[i]->setSeries({{QString(), c.accent, values}});
        }
    }

    topCpu_->setRows(s.topCpu, s.memTotal);
    topMem_->setRows(s.topMem, s.memTotal);
}
