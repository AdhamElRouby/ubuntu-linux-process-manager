#include "ActivityTab.h"
#include <QLabel>
#include <QVBoxLayout>

ActivityTab::ActivityTab(QWidget *parent) : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Activity"));
}
