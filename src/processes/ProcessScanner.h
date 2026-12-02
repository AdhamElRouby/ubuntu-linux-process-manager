#pragma once
#include "processes/ProcReader.h"
#include "shared/ProcessInfo.h"

#include <QObject>
#include <QTimer>
#include <QVector>

// Lives on its own thread: reads /proc every interval and sends the snapshot.
// Only this thread touches reader_, and the timer lives here too,
// so two reads never overlap and the UI thread never waits on /proc.
class ProcessScanner : public QObject {
    Q_OBJECT
public:
    void start(int intervalMs); // call on the scanner's thread

signals:
    void snapshotReady(const QVector<ProcessInfo> &processes);

private:
    void tick();

    ProcReader reader_;
    QTimer timer_{this}; // child, so moveToThread() moves it too
};
