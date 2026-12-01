#pragma once
#include "alerts/AlertRule.h"

#include <QObject>

class QSystemTrayIcon;

// Shows a desktop notification for a fired alert and records it in the audit log.
// Uses org.freedesktop.Notifications over D-Bus; falls back to a tray message.
class Notifier : public QObject {
    Q_OBJECT
public:
    explicit Notifier(QObject *parent = nullptr);

    static QString describe(const AlertRule &rule, double value);

public slots:
    void notify(const AlertRule &rule, double value);

private:
    bool notifyDBus(const QString &title, const QString &body);
    void notifyFallback(const QString &title, const QString &body);

    QSystemTrayIcon *tray_ = nullptr;
};
