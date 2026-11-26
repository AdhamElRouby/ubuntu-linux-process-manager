#include "AuditLog.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

// Minimal working version — Part C can extend it (rotation, more fields, ...).
void auditWrite(const QString &action, int pid, const QString &name, const QString &result) {
    const QString dir = QDir::homePath() + "/.local/share/lpm";
    QDir().mkpath(dir);

    QFile file(dir + "/audit.log");
    if (!file.open(QIODevice::Append | QIODevice::Text))
        return;

    QJsonObject entry{
        {"time",   QDateTime::currentDateTime().toString(Qt::ISODate)},
        {"user",   qEnvironmentVariable("USER")},
        {"action", action},
        {"pid",    pid},
        {"name",   name},
        {"result", result},
    };
    file.write(QJsonDocument(entry).toJson(QJsonDocument::Compact) + "\n");
}
