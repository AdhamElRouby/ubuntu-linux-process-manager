#include "alerts/Notifier.h"
#include "alerts/AlertManager.h"
#include "shared/AuditLog.h"

#include <QApplication>
#include <QDebug>
#include <QMainWindow>
#include <QMessageBox>
#include <QProcess>
#include <QSystemTrayIcon>

#ifdef LPM_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QVariantMap>
#endif

namespace {

QString formatValue(AlertRule::Metric metric, double value) {
    if (metric == AlertRule::Metric::Cpu) {
        return QString::number(value, 'f', 1) + " %";
    }
    return QString::number(value / (1024.0 * 1024.0), 'f', 0) + " MiB";
}

} // namespace

Notifier::Notifier(QObject *parent) : QObject(parent) {}

QString Notifier::describe(const AlertRule &rule, double value) {
    const QString metric = rule.metric == AlertRule::Metric::Cpu ? "CPU" : "Memory";
    return QString("%1 %2 > %3 for %4 s")
        .arg(metric, formatValue(rule.metric, value),
             formatValue(rule.metric, rule.threshold))
        .arg(AlertManager::kSustainSec);
}

void Notifier::notify(const AlertRule &rule, double value) {
    const QString body = describe(rule, value);
    const bool app = rule.target == AlertRule::Target::App;
    const QString title = QString("Proctor alert: %1%2")
        .arg(rule.displayName, app ? " (app)" : QString(" (PID %1)").arg(rule.pid));

    auditWrite("alert", app ? 0 : rule.pid, rule.displayName, body);

    if (!notifyDBus(title, body)) {
        notifyFallback(title, body);
    }
}

bool Notifier::notifyDBus(const QString &title, const QString &body) {
#ifdef LPM_HAVE_DBUS
    QDBusInterface iface("org.freedesktop.Notifications",
                         "/org/freedesktop/Notifications",
                         "org.freedesktop.Notifications",
                         QDBusConnection::sessionBus());
    if (!iface.isValid()) {
        qWarning() << "Notifier: D-Bus notifications unavailable:" << iface.lastError().message();
        return false;
    }
    // Notify(app_name, replaces_id, app_icon, summary, body, actions, hints, expire_timeout)
    QDBusReply<uint> reply = iface.call("Notify", QString("Proctor"), uint(0),
                                        QString("dialog-warning"), title, body,
                                        QStringList(), QVariantMap(), int(-1));
    if (!reply.isValid()) {
        qWarning() << "Notifier: D-Bus Notify failed:" << reply.error().message();
        return false;
    }
    return true;
#else
    Q_UNUSED(title);
    Q_UNUSED(body);
    return false;
#endif
}

void Notifier::notifyFallback(const QString &title, const QString &body) {
#ifdef Q_OS_MACOS
    // Dev convenience: Qt's tray messages are dropped for unbundled macOS apps.
    // Text goes in as arguments, never into the script itself.
    QProcess::startDetached("osascript", {
        "-e", "on run argv",
        "-e", "display notification (item 2 of argv) with title (item 1 of argv)",
        "-e", "end run",
        title, body});
    return;
#endif
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        if (!tray_) {
            tray_ = new QSystemTrayIcon(QApplication::windowIcon(), this);
            tray_->show();
        }
        tray_->showMessage(title, body, QSystemTrayIcon::Warning);
        return;
    }
    // Last resort: a non-blocking in-app message.
    // Parent it to the main window and allow only "close": a fixed-size box that
    // gets maximized breaks the Wayland protocol and kills the app.
    QWidget *parent = nullptr;
    for (QWidget *w : QApplication::topLevelWidgets()) {
        if (qobject_cast<QMainWindow *>(w)) {
            parent = w;
            break;
        }
    }
    auto *box = new QMessageBox(QMessageBox::Warning, "Proctor alert", title,
                                QMessageBox::Ok, parent);
    box->setTextFormat(Qt::PlainText); // the title holds the process name, which the process chooses
    box->setInformativeText(body);
    box->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint |
                        Qt::WindowTitleHint | Qt::WindowCloseButtonHint);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setModal(false);
    box->show();
}
