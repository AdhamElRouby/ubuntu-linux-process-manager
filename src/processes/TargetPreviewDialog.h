#pragma once
#include "shared/ProcessTarget.h"

#include <QDialog>

class QLabel;
class QListWidget;

// TEMPORARY stand-in for B's ControlWindow (same API).
class TargetPreviewDialog : public QDialog {
    Q_OBJECT
public:
    explicit TargetPreviewDialog(ProcessTarget target, QWidget *parent = nullptr);
    void setTarget(ProcessTarget target);
    void markTargetExited();

private:
    void render();

    ProcessTarget target_;
    bool exited_ = false;
    QLabel *summary_ = nullptr;
    QListWidget *members_ = nullptr;
};
