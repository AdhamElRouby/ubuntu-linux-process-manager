#include "AuditLog.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

bool auditWrite(const QString &action,
                int pid,
                const QString &name,
                const QString &result,
                QString *errorMessage) {
    const QString dir = QDir::homePath() + "/.local/share/lpm";
    if (!QDir().mkpath(dir) && !QDir(dir).exists()) {
        if (errorMessage)
            *errorMessage = QString("Could not create audit directory: %1").arg(dir);
        return false;
    }

    QFile file(dir + "/audit.log");
    if (!file.open(QIODevice::Append | QIODevice::Text)) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }

    QJsonObject entry{
        {"time",   QDateTime::currentDateTime().toString(Qt::ISODate)},
        {"user",   qEnvironmentVariable("USER")},
        {"action", action},
        {"pid",    pid},
        {"name",   name},
        {"result", result},
    };
    const QByteArray line = QJsonDocument(entry).toJson(QJsonDocument::Compact) + "\n";
    qint64 written = 0;
    while (written < line.size()) {
        const qint64 count = file.write(line.constData() + written,
                                        line.size() - written);
        if (count <= 0) {
            if (errorMessage)
                *errorMessage = file.errorString();
            return false;
        }
        written += count;
    }

    if (!file.flush()) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }

    if (errorMessage)
        errorMessage->clear();
    return true;
}
