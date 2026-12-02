// Audit log (write, parse, permissions, rotation, failures, concurrency) and the Activity tab.
#include "helpers.h"
#include "activity/ActivityTab.h"
#include "shared/AuditLog.h"
#include "shared/Theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QTreeWidget>

#include <memory>
#include <thread>
#include <vector>

class TestAuditLog : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void writesOneParsableJsonLine();
    void fileIsPrivate();
    void folderPrivateEvenIfActivityTabCreatesIt();
    void parserRejectsBrokenLines_data();
    void parserRejectsBrokenLines();
    void rotatesAfterFiveMegabytes();
    void reportsWriteFailure();
    void concurrentWritersDoNotInterleave();
    void activityShowsAndFilters();
    void activitySkipsCorruptLinesAndFollowsRotation();
    void activityHidesOldEntriesByDefault();
    void activityCapsAtTenThousandEntries();

private:
    std::unique_ptr<th::TempHome> home_;
};

static void writeRaw(const QString &path, const QByteArray &data) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::Append));
    f.write(data);
}

static QByteArray jsonLine(const QDateTime &t, const QString &action, int pid, const QString &name) {
    return QString("{\"action\":\"%1\",\"name\":\"%2\",\"pid\":%3,\"result\":\"ok\",\"time\":\"%4\",\"user\":\"tester\"}\n")
        .arg(action, name).arg(pid).arg(t.toString(Qt::ISODate)).toUtf8();
}

static QTreeWidget *table(ActivityTab &tab) { return tab.findChild<QTreeWidget *>(); }

void TestAuditLog::initTestCase() {
    QApplication::setOrganizationName("ProctorTests");
    QApplication::setApplicationName("ProctorTests");
    Theme::apply(Theme::Mode::Light);
    qRegisterMetaType<AuditEntry>("AuditEntry");
}

void TestAuditLog::init() { home_ = std::make_unique<th::TempHome>(); }
void TestAuditLog::cleanup() { home_.reset(); }

void TestAuditLog::writesOneParsableJsonLine() {
    QSignalSpy written(&AuditLog::instance(), &AuditLog::written);
    QString error;
    QVERIFY(auditWrite("stop", 1234, "firefox", "SIGTERM accepted", &error));
    QVERIFY(error.isEmpty());
    QCOMPARE(written.count(), 1);
    const QStringList lines = th::auditLines();
    QCOMPARE(lines.size(), 1);
    AuditEntry e;
    QVERIFY(parseAuditLine(lines.first().toUtf8(), e));
    QCOMPARE(e.action, QString("stop"));
    QCOMPARE(e.pid, 1234);
    QCOMPARE(e.name, QString("firefox"));
    QCOMPARE(e.result, QString("SIGTERM accepted"));
    QVERIFY(qAbs(e.time.secsTo(QDateTime::currentDateTime())) < 5);
}

void TestAuditLog::fileIsPrivate() {
    QVERIFY(auditWrite("renice", 1, "x", "ok"));
    const QFileInfo file(home_->auditPath());
    const QFileInfo dir(file.absolutePath());
    QCOMPARE(file.permissions() & 0x0077, QFileDevice::Permissions{}); // nothing for group/other
    QCOMPARE(dir.permissions() & 0x0077, QFileDevice::Permissions{});
}

// In the app the Activity tab exists before the first action is logged.
void TestAuditLog::folderPrivateEvenIfActivityTabCreatesIt() {
    { ActivityTab tab; }
    QVERIFY(auditWrite("stop", 1, "x", "ok"));
    const QFileInfo dir(QFileInfo(home_->auditPath()).absolutePath());
    QCOMPARE(dir.permissions() & 0x0077, QFileDevice::Permissions{});
}

void TestAuditLog::parserRejectsBrokenLines_data() {
    QTest::addColumn<QByteArray>("line");
    QTest::newRow("blank") << QByteArray("   ");
    QTest::newRow("not json") << QByteArray("hello world");
    QTest::newRow("cut off") << QByteArray("{\"action\":\"stop\",\"time\":\"2026-12-01T10:");
    QTest::newRow("no action") << QByteArray("{\"time\":\"2026-12-01T10:00:00\",\"pid\":5}");
    QTest::newRow("bad time") << QByteArray("{\"action\":\"stop\",\"time\":\"yesterday\"}");
    QTest::newRow("array") << QByteArray("[1,2,3]");
    QTest::newRow("binary") << QByteArray("\x00\x01\xff\xfe", 4);
}

void TestAuditLog::parserRejectsBrokenLines() {
    QFETCH(QByteArray, line);
    AuditEntry e;
    QVERIFY(!parseAuditLine(line, e));
}

void TestAuditLog::rotatesAfterFiveMegabytes() {
    QVERIFY(auditWrite("stop", 1, "first", "ok"));
    writeRaw(home_->auditPath(), QByteArray(5 * 1024 * 1024 + 10, 'x') + "\n");
    QVERIFY(auditWrite("stop", 2, "after-rotation", "ok"));
    QVERIFY(QFile::exists(home_->auditPath() + ".1"));
    QVERIFY(QFileInfo(home_->auditPath()).size() < 1024);
    QVERIFY(th::auditLines().join('\n').contains("after-rotation"));
}

void TestAuditLog::reportsWriteFailure() {
    // A file where the log folder should be: the folder can never be created.
    QDir().mkpath(home_->path() + "/.local/share");
    writeRaw(home_->path() + "/.local/share/lpm", "not a folder");
    QSignalSpy written(&AuditLog::instance(), &AuditLog::written);
    QString error;
    QVERIFY(!auditWrite("stop", 1, "x", "ok", &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(written.count(), 0);
    qInfo("reported: %s", qPrintable(error));
}

void TestAuditLog::concurrentWritersDoNotInterleave() {
    const int threads = 8, perThread = 500;
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([t] {
            for (int i = 0; i < perThread; ++i) {
                auditWrite("signal", t * 10000 + i, QString("worker-%1").arg(t), QString(200, 'r'));
            }
        });
    }
    for (std::thread &w : workers) {
        w.join();
    }
    const QStringList lines = th::auditLines();
    QCOMPARE(lines.size(), threads * perThread);
    for (const QString &l : lines) {
        AuditEntry e;
        QVERIFY2(parseAuditLine(l.toUtf8(), e), qPrintable(l.left(80)));
    }
}

void TestAuditLog::activityShowsAndFilters() {
    ActivityTab tab;
    QCOMPARE(table(tab)->topLevelItemCount(), 0);
    auditWrite("stop", 100, "firefox", "Process exited after SIGTERM");
    auditWrite("renice", 200, "make", "Nice value for PID 200 is now 10.");
    auditWrite("force-kill", 300, "train.py", "SIGKILL accepted");
    auditWrite("alert", 0, "build", "CPU 80.0 % > 50.0 % for 5 s");
    QCOMPARE(table(tab)->topLevelItemCount(), 4);
    QCOMPARE(table(tab)->topLevelItem(0)->text(2), QString("Alert")); // newest first; unknown action gets a label

    QList<QComboBox *> combos = tab.findChildren<QComboBox *>();
    QComboBox *action = combos.at(0);
    action->setCurrentIndex(action->findData("renice"));
    QCOMPARE(table(tab)->topLevelItemCount(), 1);
    QCOMPARE(table(tab)->topLevelItem(0)->text(3), QString("make (200)"));
    action->setCurrentIndex(action->findData("alert")); // added to the filter automatically
    QCOMPARE(table(tab)->topLevelItemCount(), 1);
    action->setCurrentIndex(0);

    QLineEdit *search = tab.findChild<QLineEdit *>();
    search->setText("300");
    QCOMPARE(table(tab)->topLevelItemCount(), 1);
    search->setText("FIREFOX");
    QCOMPARE(table(tab)->topLevelItemCount(), 1);
    search->setText("nothing matches this");
    QCOMPARE(table(tab)->topLevelItemCount(), 0);
}

void TestAuditLog::activitySkipsCorruptLinesAndFollowsRotation() {
    ActivityTab tab;
    auditWrite("stop", 1, "a", "ok");
    writeRaw(home_->auditPath(), "garbage line\n{\"action\":\n\x01\x02\n");
    auditWrite("stop", 2, "b", "ok"); // triggers a read of everything appended
    QCOMPARE(table(tab)->topLevelItemCount(), 2);

    QVERIFY(QFile::rename(home_->auditPath(), home_->auditPath() + ".1")); // rotation
    auditWrite("pause", 3, "c", "ok");
    QCOMPARE(table(tab)->topLevelItemCount(), 1);
    QCOMPARE(table(tab)->topLevelItem(0)->text(3), QString("c (3)"));
}

void TestAuditLog::activityHidesOldEntriesByDefault() {
    QDir().mkpath(QFileInfo(home_->auditPath()).absolutePath());
    const QDateTime now = QDateTime::currentDateTime();
    writeRaw(home_->auditPath(), jsonLine(now.addDays(-3), "stop", 1, "old") + jsonLine(now.addSecs(-60), "stop", 2, "recent"));
    ActivityTab tab;
    QCOMPARE(table(tab)->topLevelItemCount(), 1); // "Last 24 hours" is the default
    QComboBox *time = tab.findChildren<QComboBox *>().at(1);
    time->setCurrentIndex(time->findData(0));     // "All time"
    QCOMPARE(table(tab)->topLevelItemCount(), 2);
}

void TestAuditLog::activityCapsAtTenThousandEntries() {
    QDir().mkpath(QFileInfo(home_->auditPath()).absolutePath());
    const QDateTime now = QDateTime::currentDateTime();
    QByteArray data;
    for (int i = 0; i < 12000; ++i) {
        data += jsonLine(now, "signal", i + 1, QString("p%1").arg(i));
    }
    writeRaw(home_->auditPath(), data);
    QElapsedTimer t;
    t.start();
    ActivityTab tab;
    const qint64 ms = t.elapsed();
    QCOMPARE(table(tab)->topLevelItemCount(), 10000); // newest 10,000 kept
    QCOMPARE(table(tab)->topLevelItem(0)->text(3), QString("p11999 (12000)"));
    qInfo("loaded 12,000-line log (kept 10,000) in %lld ms", ms);
}

QTEST_MAIN(TestAuditLog)
#include "test_auditlog.moc"
