// AppGrouper and ProcessTree: grouping by cgroup, the PPID tree and search, on synthetic data.
#include "helpers.h"
#include "processes/AppGrouper.h"
#include "processes/ProcessTree.h"

#include <QTest>

#include <atomic>
#include <chrono>
#include <future>
#include <thread>

using th::fake;

class TestGrouping : public QObject {
    Q_OBJECT

private slots:
    void servicesAndApps();
    void kernelThreads();
    void catchAllCgroupSplitsByTree();
    void shWrapperIsSkippedForName();
    void processLabels_data();
    void processLabels();
    void parentLoopDoesNotHang();
    void pidTreeNestsChildren();
    void pidTreeHandlesBrokenParents();
    void deepChain();
    void searchByNameUserAndPid();
};

static const AppGroup *groupWithKey(const QVector<AppGroup> &groups, const QString &key) {
    for (const AppGroup &g : groups) {
        if (g.key == key) {
            return &g;
        }
    }
    return nullptr;
}

static int countNodes(const ProcessNode &node) {
    int n = node.kind == ProcessNode::Kind::Process ? 1 : 0;
    for (const ProcessNode &c : node.children) {
        n += countNodes(c);
    }
    return n;
}

void TestGrouping::servicesAndApps() {
    const QString ff = "/user.slice/user-1000.slice/user@1000.service/app.slice/app-gnome-firefox-1.scope";
    const QVector<ProcessInfo> all{
        fake(1, 0, "systemd", "/init.scope", "root"),
        fake(950, 1, "nginx", "/system.slice/nginx.service", "root", 1.0, 10, "nginx: master process"),
        fake(951, 950, "nginx", "/system.slice/nginx.service", "www-data", 2.0, 5, "nginx: worker process"),
        fake(1234, 1100, "firefox", ff, "alice", 30.0, 400, "/usr/lib/firefox/firefox"),
        fake(1301, 1234, "Web Content", ff, "alice", 10.0, 200, "/usr/lib/firefox/firefox -contentproc"),
    };
    const QVector<AppGroup> groups = groupByApp(all);
    QCOMPARE(groups.size(), 3);

    const AppGroup *nginx = groupWithKey(groups, "/system.slice/nginx.service");
    QVERIFY(nginx);
    QCOMPARE(nginx->category, AppCategory::Services);
    QCOMPARE(nginx->processes.size(), 2);
    QCOMPARE(nginx->cpu, 3.0);
    QCOMPARE(nginx->mem, qint64(15));
    QCOMPARE(nginx->user, QString("mixed"));
    QCOMPARE(nginx->displayName, QString("nginx"));

    const AppGroup *firefox = groupWithKey(groups, ff);
    QVERIFY(firefox);
    QCOMPARE(firefox->category, AppCategory::MyApps);
    QCOMPARE(firefox->displayName, QString("firefox"));
    QCOMPARE(firefox->user, QString("alice"));

    const AppGroup *system = groupWithKey(groups, "system");
    QVERIFY(system);
    QCOMPARE(system->displayName, QString("System"));
}

void TestGrouping::kernelThreads() {
    const QVector<ProcessInfo> all{
        fake(2, 0, "kthreadd", "/", "root", 0, 0, ""),
        fake(14, 2, "kworker/0:1", "/", "root", 0, 0, ""),
        fake(15, 2, "rcu_gp", "/", "root", 0, 0, ""),
    };
    const QVector<AppGroup> groups = groupByApp(all);
    QCOMPARE(groups.size(), 1);
    QCOMPARE(groups[0].key, QString("kernel"));
    QCOMPARE(groups[0].category, AppCategory::Kernel);
    QCOMPARE(groups[0].processes.size(), 3);
    QCOMPARE(groups[0].displayName, QString("Kernel threads"));
}

// WSL and containers put everything in "/": each tree under the init process becomes one app.
void TestGrouping::catchAllCgroupSplitsByTree() {
    const QVector<ProcessInfo> all{
        fake(1, 0, "init", "/", "root"),
        fake(500, 1, "bash", "/", "alice"),
        fake(600, 500, "python3", "/", "alice", 50.0, 1000, "python3 train.py"),
        fake(300, 1, "cron", "/", "root"),
    };
    const QVector<AppGroup> groups = groupByApp(all);
    const AppGroup *shell = groupWithKey(groups, "tree:500:50000");
    QVERIFY(shell);
    QCOMPARE(shell->processes.size(), 2);
    QCOMPARE(shell->category, AppCategory::MyApps);
    const AppGroup *cron = groupWithKey(groups, "tree:300:30000");
    QVERIFY(cron);
    QCOMPARE(cron->category, AppCategory::Other); // root-owned tree
}

void TestGrouping::shWrapperIsSkippedForName() {
    const QString cg = "/system.slice/app.service";
    const QVector<ProcessInfo> all{
        fake(700, 1, "sh", cg, "root", 0, 0, "/bin/sh -c java -jar app.jar"),
        fake(701, 700, "java", cg, "root", 0, 0, "java -jar app.jar"),
    };
    QCOMPARE(groupByApp(all).first().displayName, QString("java"));
}

void TestGrouping::processLabels_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("cmdline");
    QTest::addColumn<QString>("label");
    QTest::newRow("same as name") << "firefox" << "/usr/lib/firefox/firefox" << "firefox";
    QTest::newRow("login shell") << "bash" << "-bash" << "bash";
    QTest::newRow("sshd title") << "sshd" << "sshd: /usr/sbin/sshd -D" << "sshd";
    QTest::newRow("comm cut at 15") << "gnome-terminal-" << "/usr/libexec/gnome-terminal-server" << "gnome-terminal-server";
    QTest::newRow("thread name") << "MainThread" << "node server.js" << "MainThread (node)";
    QTest::newRow("kernel thread") << "kworker/0:1" << "" << "kworker/0:1";
}

void TestGrouping::processLabels() {
    QFETCH(QString, name);
    QFETCH(QString, cmdline);
    QFETCH(QString, label);
    QCOMPARE(processLabel(fake(10, 1, name, "/", "alice", 0, 0, cmdline)), label);
}

// A PID reused during one scan can make two processes point at each other as parents.
// Grouping must still finish.
void TestGrouping::parentLoopDoesNotHang() {
    const QVector<ProcessInfo> all{
        fake(800, 801, "worker-a", "/", "alice"),
        fake(801, 800, "worker-b", "/", "alice"),
    };
    auto result = std::async(std::launch::async, [all] { return groupByApp(all).size(); });
    const bool finished = result.wait_for(std::chrono::seconds(3)) == std::future_status::ready;
    if (!finished) {
        // The worker never returns. Destroying an async future waits for it, so keep it alive.
        auto *stuck = new decltype(result)(std::move(result));
        Q_UNUSED(stuck);
        QFAIL("groupByApp() never returned for a parent loop (infinite loop)");
    }
    QVERIFY(result.get() >= 1);
}

void TestGrouping::pidTreeNestsChildren() {
    const QVector<ProcessInfo> all{
        fake(1, 0, "systemd"), fake(10, 1, "bash"), fake(11, 10, "vim"), fake(12, 10, "make"),
    };
    const ProcessNode root = buildPidTree(all);
    QCOMPARE(root.count, 4);
    QCOMPARE(root.children.size(), 1);
    const ProcessNode &init = root.children.first();
    QCOMPARE(init.info.pid, 1);
    QCOMPARE(init.children.size(), 1);
    QCOMPARE(init.children.first().info.pid, 10);
    QCOMPARE(init.children.first().children.size(), 2);
}

void TestGrouping::pidTreeHandlesBrokenParents() {
    const QVector<ProcessInfo> all{
        fake(1, 0, "systemd"),
        fake(99, 5555, "orphan"),   // parent already exited -> top level
        fake(20, 20, "self-parent"),
        fake(30, 31, "loop-a"), fake(31, 30, "loop-b"), // impossible in one instant, possible across a scan
    };
    const ProcessNode root = buildPidTree(all);
    QStringList top;
    for (const ProcessNode &n : root.children) {
        top << n.info.name;
    }
    QVERIFY(top.contains("orphan"));
    QVERIFY(top.contains("self-parent"));
    QCOMPARE(root.count, 5);
    // The two looped processes have no top-level ancestor: they are left out of the
    // tree for that one refresh (no hang, no crash).
    QCOMPARE(countNodes(root), 3);
}

void TestGrouping::deepChain() {
    const int depth = 3000;
    QVector<ProcessInfo> chain;
    for (int i = 1; i <= depth; ++i) {
        chain.append(fake(i, i - 1, QString("level%1").arg(i)));
    }
    const ProcessNode root = buildPidTree(chain);
    int levels = 0;
    const ProcessNode *n = &root;
    while (!n->children.isEmpty()) {
        n = &n->children.first();
        ++levels;
    }
    QCOMPARE(levels, depth);
    const ProcessNode filtered = filterTree(root, QString("level%1").arg(depth));
    QCOMPARE(countNodes(filtered), depth); // the match plus every ancestor
}

void TestGrouping::searchByNameUserAndPid() {
    const QVector<ProcessInfo> all{
        fake(1, 0, "systemd", "/", "root"), fake(1234, 1, "firefox", "/", "alice"),
        fake(1301, 1234, "Web Content", "/", "alice"), fake(77, 1, "cron", "/", "root"),
    };
    const ProcessNode root = buildPidTree(all);
    QCOMPARE(countNodes(filterTree(root, "FIRE")), 3);  // firefox (+ its child) + systemd as the path
    QCOMPARE(countNodes(filterTree(root, "1234")), 3);  // exact PID
    QCOMPARE(countNodes(filterTree(root, "123")), 0);   // PID match is exact, not partial
    QCOMPARE(countNodes(filterTree(root, "alice")), 3); // by user
    QCOMPARE(countNodes(filterTree(root, "  ")), 4);    // blank search keeps everything
}

QTEST_MAIN(TestGrouping)
#include "test_grouping.moc"
