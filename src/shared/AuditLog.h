#pragma once
#include <QDateTime>
#include <QMetaType>
#include <QObject>
#include <QString>

// Audit log (Part C implements, Part B calls after every action).
// Appends one JSON line to ~/.local/share/lpm/audit.log
// Example: auditWrite("stop", 1234, "firefox", "exited");
// Returns false if the entry could not be written (no permission, disk full, ...).
bool auditWrite(const QString &action, int pid, const QString &name, const QString &result);

// One line of the audit log.
struct AuditEntry {
    QDateTime time;
    QString user;
    QString action; // signal, stop, force-kill, pause, resume, renice, ...
    int pid = 0;
    QString name;
    QString result;
};
Q_DECLARE_METATYPE(AuditEntry)

QString auditLogPath();                                         // ~/.local/share/lpm/audit.log
bool parseAuditLine(const QByteArray &line, AuditEntry &entry); // false for blank or broken lines

// Lets the Activity tab update as soon as this app writes an entry.
class AuditLog : public QObject {
    Q_OBJECT
public:
    static AuditLog &instance();

signals:
    void written(const AuditEntry &entry);

private:
    AuditLog() = default;
};
