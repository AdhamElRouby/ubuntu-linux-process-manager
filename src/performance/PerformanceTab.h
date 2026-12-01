#pragma once
#include <QVector>
#include <QWidget>

class LineChart;
class QGridLayout;
class QLabel;
class QStackedWidget;
class SystemStats;
class TopList;

// Part C: live CPU (total / per core), memory + swap, disk and network graphs,
// plus the top CPU and memory consumers. Data comes from SystemStats.
class PerformanceTab : public QWidget {
    Q_OBJECT
public:
    explicit PerformanceTab(SystemStats *stats, QWidget *parent = nullptr);

private:
    void refresh();
    void applyTheme();
    void rebuildCoreCharts(int cores);

    SystemStats *stats_ = nullptr;

    LineChart *cpuChart_ = nullptr;
    LineChart *memChart_ = nullptr;
    LineChart *diskChart_ = nullptr;
    LineChart *netChart_ = nullptr;
    QLabel *cpuValue_ = nullptr;
    QLabel *cpuDetail_ = nullptr;
    QLabel *memValue_ = nullptr;
    QLabel *memDetail_ = nullptr;
    QLabel *diskValue_ = nullptr;
    QLabel *diskDetail_ = nullptr;
    QLabel *netValue_ = nullptr;
    QLabel *netDetail_ = nullptr;

    QStackedWidget *cpuStack_ = nullptr; // total chart / per-core tiles
    QWidget *coreGrid_ = nullptr;
    QGridLayout *coreLayout_ = nullptr;
    QVector<LineChart *> coreCharts_;

    TopList *topCpu_ = nullptr;
    TopList *topMem_ = nullptr;
};
