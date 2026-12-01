#pragma once
#include <QRectF>
#include <QVector>
#include <QWidget>

class QPainter;
class SystemStats;

// Compact CPU · memory · load · tasks summary in the window header.
// Hover a value for details; click to open the Performance tab.
class StatsBar : public QWidget {
    Q_OBJECT
public:
    explicit StatsBar(SystemStats *stats, QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    void clicked();

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QVector<QRectF> chipRects() const;
    QString valueText(int chip) const;
    QString tooltipText(int chip) const;
    void drawSparkline(QPainter &p, const QRectF &area) const;
    void drawMeter(QPainter &p, const QRectF &area, double percent) const;

    SystemStats *stats_ = nullptr;
};
