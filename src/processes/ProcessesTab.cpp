#include "ProcessesTab.h"
#include <QLabel>
#include <QVBoxLayout>

ProcessesTab::ProcessesTab(QWidget *parent) : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Processes"));
}
