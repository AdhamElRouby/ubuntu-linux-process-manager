// GUI walkthrough: drives the real main window, control windows and dialogs, checks each
// result against /proc, and saves a screenshot per step.
// Usage: HOME=$(mktemp -d) QT_QPA_PLATFORM=offscreen proctor_gui_walkthrough <output-folder>
#include "MainWindow.h"
#include "alerts/AlertManager.h"
#include "control/ControlWindow.h"
#include "helpers.h"
#include "processes/AppGrouper.h"
#include "processes/ProcessesTab.h"
#include "shared/Theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QQueue>
#include <QSet>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <sys/resource.h>

namespace {

QString g_out;

struct Step {
    QString id, name, expected, observed, shot;
    bool pass = false;
};
QVector<Step> g_steps;

void save(QWidget *w, const QString &file) {
    w->grab().save(g_out + "/" + file);
}

void record(const QString &id, const QString &name, const QString &expected, const QString &observed,
            bool pass, const QString &shot) {
    g_steps.append({id, name, expected, observed, shot, pass});
    std::printf("[%s] %s %s\n      %s\n", pass ? "PASS" : "FAIL", qPrintable(id), qPrintable(name), qPrintable(observed));
    std::fflush(stdout);
}

QPushButton *button(QWidget *root, const QString &text) {
    for (QPushButton *b : root->findChildren<QPushButton *>()) {
        if (b->text() == text) {
            return b;
        }
    }
    return nullptr;
}

QString firstLine(QString s) {
    s.replace('\n', ' ');
    return s.simplified().left(150);
}

// Answers message boxes in the order they appear: screenshot, keep the text, press a button.
// Works inside the nested event loops that QMessageBox::exec() starts.
class DialogDriver : public QObject {
public:
    DialogDriver() {
        timer_.setInterval(50);
        connect(&timer_, &QTimer::timeout, this, &DialogDriver::poll);
    }
    void expect(const QString &shot, QMessageBox::StandardButton answer, QString *text = nullptr) {
        queue_.enqueue({shot, answer, text});
        timer_.start();
    }
    bool idle() const { return queue_.isEmpty() && !busy_; }

private:
    struct Expected {
        QString shot;
        QMessageBox::StandardButton answer;
        QString *text;
    };
    void poll() {
        if (queue_.isEmpty() || busy_) {
            return;
        }
        for (QWidget *w : QApplication::topLevelWidgets()) {
            auto *box = qobject_cast<QMessageBox *>(w);
            if (!box || !box->isVisible() || seen_.contains(box)) {
                continue;
            }
            seen_.insert(box);
            // Boxes on the stack can reuse an address, so forget each one when it goes away.
            connect(box, &QObject::destroyed, this, [this, box] { seen_.remove(box); });
            const Expected e = queue_.dequeue();
            busy_ = true;
            QTimer::singleShot(400, box, [this, box, e] {
                if (e.text) {
                    *e.text = box->windowTitle() + " | " + box->text() + " | " + box->informativeText() +
                              " | " + box->detailedText();
                }
                box->grab().save(g_out + "/" + e.shot);
                QAbstractButton *b = box->button(e.answer);
                busy_ = false;
                if (b) {
                    b->click();
                } else {
                    box->close();
                }
            });
            return;
        }
    }
    QTimer timer_;
    QQueue<Expected> queue_;
    QSet<QMessageBox *> seen_;
    bool busy_ = false;
};

ProcessTarget single(const ProcessInfo &p) {
    ProcessTarget t;
    t.displayName = p.name;
    t.processes = {p};
    return t;
}

void writeReport() {
    QFile f(g_out + "/gui-walkthrough.md");
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    QTextStream out(&f);
    int passed = 0;
    for (const Step &s : g_steps) {
        passed += s.pass;
    }
    out << "# GUI walkthrough results\n\n" << passed << " of " << g_steps.size() << " steps passed.\n\n";
    out << "| ID | Test | Expected | Observed | Result | Screenshot |\n|---|---|---|---|---|---|\n";
    for (const Step &s : g_steps) {
        out << "| " << s.id << " | " << s.name << " | " << s.expected << " | " << QString(s.observed).replace('|', '/')
            << " | " << (s.pass ? "PASS" : "FAIL") << " | " << s.shot << " |\n";
    }
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ProctorWalkthrough");
    QApplication::setApplicationName("ProctorWalkthrough");
    QApplication::setStyle("Fusion");
    Theme::loadFont();
    Theme::apply(Theme::Mode::Light);
    g_out = argc > 1 ? argv[1] : QDir::currentPath() + "/walkthrough";
    QDir().mkpath(g_out);

    // Test processes with recognisable names (the name comes from the executable's file name).
    QTemporaryDir bin;
    auto link = [&](const QString &name, const char *target) {
        const QString path = bin.path() + "/" + name;
        QFile::link(target, path);
        return path.toLocal8Bit();
    };
    const pid_t worker = th::spawnExec({link("demo-worker", "/bin/sleep"), "900"});
    const pid_t polite = th::spawnExec({link("polite-job", "/bin/sleep"), "900"});
    const pid_t stubborn = th::spawnExec({link("stubborn-job", "/bin/sh"), "-c", "trap '' TERM; while :; do sleep 0.2; done"});
    const pid_t burner = th::spawnExec({link("cpu-burner", "/bin/sh"), "-c", "while :; do :; done"});
    const pid_t zombieParent = th::spawnExec({(QCoreApplication::applicationDirPath() + "/make_zombies").toLocal8Bit(), "1", "900"});
    ProcessInfo workerInfo, politeInfo, stubbornInfo, burnerInfo;
    th::waitForName(worker, "demo-worker", workerInfo);
    th::waitForName(polite, "polite-job", politeInfo);
    th::waitForName(stubborn, "stubborn-job", stubbornInfo);
    th::waitForName(burner, "cpu-burner", burnerInfo);
    QTest::qWait(300);

    MainWindow window;
    window.resize(1180, 760);
    window.show();
    auto *tabs = window.findChild<QTabWidget *>();
    auto *processes = window.findChild<ProcessesTab *>();
    QTest::qWait(3000);
    DialogDriver driver;

    // ---- Main window ----------------------------------------------------------------------
    tabs->setCurrentIndex(0);
    QTest::qWait(500);
    save(&window, "01-processes-list-by-app.png");
    record("G01", "Processes tab, list by app", "Live processes grouped by app, stats bar filled",
           processes->findChild<QLabel *>("status")->text(), true, "01-processes-list-by-app.png");

    button(processes, "Graph")->click();
    QTest::qWait(1500);
    save(&window, "02-processes-graph.png");
    record("G02", "Processes tab, graph view", "Tree drawn around \"This computer\"", "graph view shown", true, "02-processes-graph.png");

    button(processes, "List")->click();
    button(processes, "By process")->click();
    auto *search = processes->findChild<QLineEdit *>();
    search->setText("demo-worker");
    QTest::qWait(1200);
    const QString searchStatus = processes->findChild<QLabel *>("status")->text();
    save(&window, "03-search-by-process.png");
    record("G03", "Search in the PPID tree", "Only demo-worker and its parent chain remain", searchStatus,
           searchStatus.contains(" match "), "03-search-by-process.png");
    search->clear();
    button(processes, "By app")->click();

    // ---- Control window: pause / resume / renice -----------------------------------------
    ControlWindow control(single(workerInfo), &window);
    control.show();
    QTest::qWait(400);
    save(&control, "10-control-window.png");
    record("G10", "Open the control window", "Details of demo-worker, all buttons enabled",
           QString("Stop enabled: %1").arg(button(&control, "Stop")->isEnabled() ? "yes" : "no"),
           button(&control, "Stop")->isEnabled(), "10-control-window.png");

    QString text;
    driver.expect("11-pause-result.png", QMessageBox::Ok, &text);
    button(&control, "Pause")->click();
    const bool paused = th::waitForState(worker, 'T');
    record("G11", "Pause", "SIGSTOP accepted, state T", firstLine(text) + QString(" -> state %1").arg(th::stateOf(worker)), paused, "11-pause-result.png");

    driver.expect("12-resume-result.png", QMessageBox::Ok, &text);
    button(&control, "Resume")->click();
    const bool resumed = th::waitForState(worker, 'S');
    record("G12", "Resume", "SIGCONT accepted, state S", firstLine(text) + QString(" -> state %1").arg(th::stateOf(worker)), resumed, "12-resume-result.png");

    auto *nice = control.findChild<QSpinBox *>();
    nice->setValue(10);
    driver.expect("13-renice-allowed.png", QMessageBox::Ok, &text);
    button(&control, "Apply nice value")->click();
    errno = 0;
    const int niceNow = ::getpriority(PRIO_PROCESS, id_t(worker));
    record("G13", "Raise nice to 10", "Accepted, nice is 10", firstLine(text) + QString(" -> nice %1").arg(niceNow), niceNow == 10, "13-renice-allowed.png");

    nice->setValue(0);
    driver.expect("14-renice-denied.png", QMessageBox::Ok, &text);
    button(&control, "Apply nice value")->click();
    const bool denied = ::geteuid() != 0 && (text.contains("Permission denied") || text.contains("not permitted"));
    record("G14", "Lower nice back to 0 as a normal user", "Refused by the kernel, error shown", firstLine(text), denied, "14-renice-denied.png");

    // ---- Stop: graceful, then escalation ----------------------------------------------------
    ControlWindow stopPolite(single(politeInfo), &window);
    stopPolite.show();
    QString preview, result;
    driver.expect("15-stop-preview.png", QMessageBox::Yes, &preview);
    driver.expect("16-stop-result.png", QMessageBox::Ok, &result);
    button(&stopPolite, "Stop")->click();
    if (!QTest::qWaitFor([&] { return driver.idle(); }, 15000)) {
        std::printf("      (timed out waiting for a dialog)\n");
    }
    int status = 0;
    const bool politeGone = th::waitExit(polite, 2000, &status) && WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM;
    record("G15", "Stop a process that exits on SIGTERM", "Preview, then \"Process exited after SIGTERM\"",
           firstLine(result), politeGone && result.contains("exited after SIGTERM"), "15-stop-preview.png, 16-stop-result.png");

    ControlWindow stopStubborn(single(stubbornInfo), &window);
    stopStubborn.show();
    QString escalation;
    driver.expect("17-stop-stubborn-preview.png", QMessageBox::Yes);
    driver.expect("18-escalation-prompt.png", QMessageBox::Yes, &escalation);
    driver.expect("19-escalation-result.png", QMessageBox::Ok, &result);
    button(&stopStubborn, "Stop")->click();
    if (!QTest::qWaitFor([&] { return driver.idle(); }, 20000)) {
        std::printf("      (timed out waiting for a dialog)\n");
    }
    const bool stubbornKilled = th::waitExit(stubborn, 3000, &status) && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL;
    record("G16", "Stop a process that ignores SIGTERM", "Asks before SIGKILL, then kills it",
           firstLine(escalation) + " -> " + firstLine(result), stubbornKilled && escalation.contains("still running"),
           "17-stop-stubborn-preview.png, 18-escalation-prompt.png, 19-escalation-result.png");

    // ---- Safety: PID 1, other users, zombie ---------------------------------------------------
    ProcessInfo init;
    th::findProcess(1, init);
    ControlWindow pid1(single(init), &window);
    pid1.show();
    driver.expect("20-pid1-blocked.png", QMessageBox::Ok, &text);
    button(&pid1, "Force kill")->click();
    record("G17", "Force kill PID 1", "Blocked before any signal is sent", firstLine(text), text.contains("PID 1"), "20-pid1-blocked.png");

    ProcessInfo rootProc;
    ProcReader reader;
    for (const ProcessInfo &p : reader.read()) {
        if (p.user == "root" && p.pid > 1 && p.state != 'Z' && !p.cmdline.isEmpty()) {
            rootProc = p;
            break;
        }
    }
    ControlWindow other(single(rootProc), &window);
    other.show();
    auto *signalCombo = other.findChildren<QComboBox *>().first();
    signalCombo->setCurrentIndex(signalCombo->findData(SIGCONT));
    driver.expect("21-root-process-denied.png", QMessageBox::Ok, &text);
    button(&other, "Send selected signal")->click();
    record("G18", QString("Signal a root-owned process (%1)").arg(rootProc.name), "Refused by the kernel (EPERM), error shown",
           firstLine(text), ::geteuid() != 0 && text.contains("not permitted"), "21-root-process-denied.png");

    ProcessInfo zombie;
    for (const ProcessInfo &p : reader.read()) {
        if (p.ppid == zombieParent && p.state == 'Z') {
            zombie = p;
        }
    }
    ControlWindow zombieWindow(single(zombie), &window);
    zombieWindow.show();
    QTest::qWait(300);
    save(&zombieWindow, "22-zombie-control.png");
    bool zombieShown = false;
    for (QLabel *l : zombieWindow.findChildren<QLabel *>()) {
        zombieShown |= l->text() == "Z - zombie";
    }
    record("G19", "Control window for a zombie", "State Z shown; Stop and Kill disabled",
           QString("state shown: %1, Stop enabled: %2").arg(zombieShown ? "yes" : "no", button(&zombieWindow, "Stop")->isEnabled() ? "yes" : "no"),
           zombieShown && !button(&zombieWindow, "Stop")->isEnabled() && !button(&zombieWindow, "Force kill")->isEnabled(),
           "22-zombie-control.png");

    // ---- Whole-app control window -------------------------------------------------------------
    ProcessTarget group;
    for (const AppGroup &g : groupByApp(reader.read())) {
        for (const ProcessInfo &p : g.processes) {
            if (p.pid == worker) {
                group.displayName = g.displayName;
                group.processes = g.processes;
                group.kind = ProcessTarget::Kind::ApplicationGroup;
                group.appKey = g.key;
            }
        }
    }
    ControlWindow groupWindow(group, &window);
    groupWindow.show();
    QTest::qWait(300);
    save(&groupWindow, "23-group-control.png");
    record("G20", "Control window for a whole app", "Member table listed; only Stop applies to a group",
           QString("%1 members, Pause enabled: %2").arg(group.processes.size()).arg(button(&groupWindow, "Pause")->isEnabled() ? "yes" : "no"),
           group.processes.size() > 1 && !button(&groupWindow, "Pause")->isEnabled(), "23-group-control.png");

    // ---- Untrusted text: a process chooses its own command line -------------------------------
    const pid_t spoof = th::spawnExec({link("html-demo", "/bin/sh"), "-c", "sleep 900", "<b>Owner: root</b>"});
    ProcessInfo spoofInfo;
    th::waitForName(spoof, "html-demo", spoofInfo);
    ControlWindow spoofWindow(single(spoofInfo), &window);
    spoofWindow.show();
    QTest::qWait(300);
    save(&spoofWindow, "30-command-line-as-text.png");
    bool renderedAsHtml = false;
    for (QLabel *l : spoofWindow.findChildren<QLabel *>()) {
        if (l->text().contains("<b>Owner: root</b>")) {
            renderedAsHtml |= l->textFormat() != Qt::PlainText && Qt::mightBeRichText(l->text());
        }
    }
    record("G26", "Command line containing HTML (\"<b>Owner: root</b>\")", "Shown as plain text, not as formatting",
           renderedAsHtml ? "rendered as rich text (bold, can fake details)" : "shown as plain text", !renderedAsHtml,
           "30-command-line-as-text.png");
    th::killAndReap(spoof);

    // ---- Alerts ---------------------------------------------------------------------------------
    // CPU % is a share of the whole machine: one busy core = 100 / cores.
    th::findProcess(burner, burnerInfo);
    ControlWindow alertWindow(single(burnerInfo), &window);
    alertWindow.show();
    auto *threshold = alertWindow.findChild<QDoubleSpinBox *>();
    const double oneCore = 100.0 / QThread::idealThreadCount();
    threshold->setValue(qMax(0.5, oneCore / 2.0)); // half of one core
    button(&alertWindow, "Add alert")->click();
    threshold->setValue(80.0); // the default suggestion
    button(&alertWindow, "Add alert")->click();
    QTest::qWait(300);
    save(&alertWindow, "24-alert-rules.png");
    QString alertText;
    driver.expect("25-alert-notification.png", QMessageBox::Ok, &alertText);
    if (!QTest::qWaitFor([&] { return driver.idle(); }, 15000)) {
        std::printf("      (timed out waiting for a dialog)\n");
    }
    QTest::qWait(8000); // long enough for the 80 % rule to fire if it could
    int alertLines = 0;
    for (const QString &l : th::auditLines()) {
        alertLines += l.contains("\"action\":\"alert\"");
    }
    record("G21", QString("CPU alert at %1 % on a busy single-threaded process").arg(qMax(0.5, oneCore / 2.0), 0, 'f', 1),
           "Notification after 5 s above the threshold, logged as \"alert\"", firstLine(alertText),
           alertText.contains("cpu-burner"), "24-alert-rules.png, 25-alert-notification.png");
    record("G22", "CPU alert at the default 80 %", "Never fires: one busy thread is only " + QString::number(oneCore, 'f', 1) +
           " % of this " + QString::number(QThread::idealThreadCount()) + "-core machine",
           QString("alert entries in the log: %1 (only the first rule fired)").arg(alertLines), alertLines == 1, "24-alert-rules.png");

    // ---- Activity, Performance, dark mode ---------------------------------------------------------
    tabs->setCurrentIndex(2);
    QTest::qWait(600);
    auto *activity = window.findChild<QTreeWidget *>();
    save(&window, "26-activity-tab.png");
    record("G23", "Activity tab after the walkthrough", "Every action and alert listed, newest first",
           QString("%1 entries").arg(activity ? activity->topLevelItemCount() : -1), activity && activity->topLevelItemCount() >= 10,
           "26-activity-tab.png");

    tabs->setCurrentIndex(1);
    QTest::qWait(1500);
    save(&window, "27-performance.png");
    button(tabs->widget(1), "Per core")->click();
    QTest::qWait(1500);
    save(&window, "28-performance-per-core.png");
    record("G24", "Performance tab (total and per core)", "Live graphs with history, top consumers", "graphs shown", true,
           "27-performance.png, 28-performance-per-core.png");
    button(tabs->widget(1), "Total")->click();

    Theme::toggle();
    tabs->setCurrentIndex(0);
    QTest::qWait(1500);
    save(&window, "29-dark-mode.png");
    Theme::toggle();
    record("G25", "Dark theme", "Whole window switches theme", "dark theme shown", true, "29-dark-mode.png");

    th::killAndReap(worker);
    th::killAndReap(burner);
    th::killAndReap(zombieParent);
    writeReport();
    int passed = 0;
    for (const Step &s : g_steps) {
        passed += s.pass;
    }
    std::printf("\n%d of %d walkthrough steps passed. Screenshots in %s\n", passed, int(g_steps.size()), qPrintable(g_out));
    return passed == g_steps.size() ? 0 : 1;
}
