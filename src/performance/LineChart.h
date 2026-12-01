#pragma once
#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

// Themed line chart for the last N samples (newest on the right). Hover shows values.
// Drawn with QPainter so the project only needs qt6-base-dev (no Qt Charts).
class LineChart : public QWidget {
    Q_OBJECT
public:
    struct Series {
        QString name;
        QColor color;
        QVector<double> values; // oldest first
    };
    enum class Scale {
        Percent, // fixed 0..100 %
        Rate     // bytes/s, axis grows in steps (256 KB/s, 1 MB/s, 4 MB/s, ...)
    };

    explicit LineChart(QWidget *parent = nullptr);

    void setScale(Scale scale);
    void setCompact(bool compact);       // small tile: no axis labels, title + value on top
    void setTitle(const QString &title); // shown in compact mode
    void setSeries(const QVector<Series> &series);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRectF plotRect() const;
    QFont labelFont() const;
    double axisMax() const;
    QString formatValue(double value) const; // "1.2 MB/s", "45%"
    QString axisLabel(double value) const;   // "4 MB/s" (no ".0" on the round axis steps)

    QVector<Series> series_;
    Scale scale_ = Scale::Percent;
    int capacity_ = 60; // samples across the full width
    bool compact_ = false;
    QString title_;
    int hover_ = -1; // samples before the newest one, -1 = not hovering
};
