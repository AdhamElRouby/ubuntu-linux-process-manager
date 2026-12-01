#include "shared/AuditLog.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>

namespace {

constexpr qint64 MaxLogBytes = 5 * 1024 * 1024;
QMutex writeMutex;

void setError(QString *errorMessage, const QString &message) {
    if (errorMessage) {
        *errorMessage = message;
    }
}

} // namespace

QString auditLogPath() {
    return QDir::homePath() + "/.local/share/lpm/audit.log";
}

AuditLog &AuditLog::instance() {
    static AuditLog log;
    return log;
}

bool auditWrite(const QString &action,
                int pid,
                const QString &name,
                const QString &result,
                QString *errorMessage) {
    AuditEntry entry;
    entry.time = QDateTime::currentDateTime();
    entry.user = qEnvironmentVariable("USER");
    entry.action = action;
    entry.pid = pid;
    entry.name = name;
    entry.result = result;

    const QJsonObject json{
        {"time", entry.time.toString(Qt::ISODate)},
        {"user", entry.user},
        {"action", entry.action},
        {"pid", entry.pid},
        {"name", entry.name},
        {"result", entry.result},
    };
    const QByteArray line = QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';

    {
        // Multiple callers in this process should not interleave bytes within
        // a JSON line written by this process.
        QMutexLocker lock(&writeMutex);

        const QString path = auditLogPath();
        const QString dir = QFileInfo(path).absolutePath();
        const bool newDir = !QFileInfo::exists(dir);
        if (!QDir().mkpath(dir)) {
            setError(errorMessage, QString("Could not create audit directory: %1").arg(dir));
            return false;
        }
        if (newDir) {
            QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                           QFileDevice::ExeOwner);
        }

        // Keep one previous file so the audit log cannot grow without bound.
        if (QFileInfo(path).size() > MaxLogBytes) {
            const QString backupPath = path + ".1";
            if (QFileInfo::exists(backupPath) && !QFile::remove(backupPath)) {
                setError(errorMessage, QString("Could not remove old audit log: %1").arg(backupPath));
                return false;
            }
            if (!QFile::rename(path, backupPath)) {
                setError(errorMessage, QString("Could not rotate audit log: %1").arg(path));
                return false;
            }
        }

        QFile file(path);
        const bool newFile = !file.exists();
        if (!file.open(QIODevice::Append | QIODevice::Text)) {
            setError(errorMessage, file.errorString());
            return false;
        }
        if (newFile) {
            // Process names and PIDs in this file are private to its owner.
            file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }

        // QFile may report a partial write. Continue until the complete record
        // is appended, then flush so disk-full and delayed write errors surface.
        qint64 written = 0;
        while (written < line.size()) {
            const qint64 count = file.write(line.constData() + written,
                                            line.size() - written);
            if (count <= 0) {
                setError(errorMessage, file.errorString());
                return false;
            }
            written += count;
        }
        if (!file.flush()) {
            setError(errorMessage, file.errorString());
            return false;
        }
    }

    if (errorMessage) {
        errorMessage->clear();
    }
    // Emit after releasing the mutex so connected slots can safely read the file.
    emit AuditLog::instance().written(entry);
    return true;
}

bool parseAuditLine(const QByteArray &line, AuditEntry &entry) {
    const QByteArray trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    const QJsonObject object = doc.object();
    entry.time = QDateTime::fromString(object.value("time").toString(), Qt::ISODate);
    entry.user = object.value("user").toString();
    entry.action = object.value("action").toString();
    entry.pid = object.value("pid").toInt();
    entry.name = object.value("name").toString();
    entry.result = object.value("result").toString();
    return entry.time.isValid() && !entry.action.isEmpty();
}
