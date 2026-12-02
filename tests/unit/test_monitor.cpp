// ProcessMonitor: snapshots arrive on the UI thread at the set interval; shutdown is clean.
#include "helpers.h"
#include "processes/ProcessMonitor.h"

#include <QSignalSpy>
#include <QTest>

class TestMonitor : public QObject {
    Q_OBJECT

private slots:
    void deliversOnUiThreadAtInterval();
    void stopsQuickly();
};

void TestMonitor::deliversOnUiThreadAtInterval() {
    ProcessMonitor monitor;
    QList<qint64> arrivals;
    bool onUiThread = true;
    QElapsedTimer t;
    t.start();
    connect(&monitor, &ProcessMonitor::processesUpdated, this, [&](const QVector<ProcessInfo> &list) {
        onUiThread &= QThread::currentThread() == qApp->thread();
        QVERIFY(!list.isEmpty());
        arrivals << t.elapsed();
    });
    monitor.start(200);
    QTRY_VERIFY_WITH_TIMEOUT(arrivals.size() >= 6, 3000);
    QVERIFY(onUiThread);
    QVERIFY(!monitor.latest().isEmpty());
    QList<qint64> gaps;
    for (int i = 2; i < arrivals.size(); ++i) {
        gaps << arrivals[i] - arrivals[i - 1];
    }
    for (qint64 g : gaps) {
        QVERIFY2(g > 120 && g < 400, qPrintable(QString("gap %1 ms").arg(g)));
    }
}

void TestMonitor::stopsQuickly() {
    QElapsedTimer t;
    {
        ProcessMonitor monitor;
        monitor.start(1000);
        QTest::qWait(300);
        t.start();
    } // destructor stops the scanner thread
    QVERIFY2(t.elapsed() < 1500, qPrintable(QString("shutdown took %1 ms").arg(t.elapsed())));
}

QTEST_MAIN(TestMonitor)
#include "test_monitor.moc"
