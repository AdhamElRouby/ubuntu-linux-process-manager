#include "PerformanceTab.h"
#include <QLabel>
#include <QVBoxLayout>

PerformanceTab::PerformanceTab(QWidget *parent) : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Performance"));
}
