#include "processes/TargetPreviewDialog.h"

#include "shared/ProcessState.h"

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

TargetPreviewDialog::TargetPreviewDialog(ProcessTarget target, QWidget *parent)
    : QDialog(parent), target_(std::move(target)) {
    auto *layout = new QVBoxLayout(this);
    summary_ = new QLabel(this);
    summary_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    members_ = new QListWidget(this);
    layout->addWidget(summary_);
    layout->addWidget(members_);
    resize(460, 360);
    render();
}

void TargetPreviewDialog::setTarget(ProcessTarget target) {
    target_ = std::move(target);
    render();
}

void TargetPreviewDialog::markTargetExited() {
    exited_ = true;
    render();
}

void TargetPreviewDialog::render() {
    const bool group = target_.isGroup();
    setWindowTitle(target_.displayName + (group ? " (app)" : ""));

    double cpu = 0;
    qint64 mem = 0;
    for (const ProcessInfo &p : target_.processes) {
        cpu += p.cpu;
        mem += p.mem;
    }
    QString text = QString("<b>%1</b> — %2 process(es)<br>CPU %3% · Memory %4 MB")
                       .arg(target_.displayName.toHtmlEscaped())
                       .arg(target_.processes.size())
                       .arg(cpu, 0, 'f', 1)
                       .arg(mem / (1024.0 * 1024.0), 0, 'f', 1);
    if (exited_) {
        text += "<br><font color='#b00020'>This process is no longer running.</font>";
    }
    summary_->setText(text);

    members_->clear();
    for (const ProcessInfo &p : target_.processes) {
        members_->addItem(QString("%1  %2  [%3]  %4")
                              .arg(p.pid)
                              .arg(p.name, stateName(p.state), p.cmdline));
    }
}
