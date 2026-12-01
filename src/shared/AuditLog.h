#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QMetaType>
#include <QObject>
#include <QString>

// One parsed line from the audit log, also used to update the Activity tab.
struct AuditEntry {
    QDateTime time;
    QString user;
    QString action;
    int pid = 0;
    QString name;
    QString result;
};
Q_DECLARE_METATYPE(AuditEntry)

// Append one JSON line to ~/.local/share/lpm/audit.log. Returns false and
// provides a human-readable reason when the directory or write fails.
bool auditWrite(const QString &action,
                int pid,
                const QString &name,
                const QString &result,
                QString *errorMessage = nullptr);

QString auditLogPath();
bool parseAuditLine(const QByteArray &line, AuditEntry &entry);

// Notifies the Activity tab after a successful in-process log write.
class AuditLog : public QObject {
    Q_OBJECT
public:
    static AuditLog &instance();

signals:
    void written(const AuditEntry &entry);

private:
    AuditLog() = default;
};
