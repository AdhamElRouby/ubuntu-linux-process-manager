#include "shared/AuditLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>

namespace {

constexpr qint64 MaxLogBytes = 5 * 1024 * 1024; // then audit.log -> audit.log.1
QMutex writeMutex;

} // namespace

QString auditLogPath() {
    return QDir::homePath() + "/.local/share/lpm/audit.log";
}

AuditLog &AuditLog::instance() {
    static AuditLog log;
    return log;
}

bool auditWrite(const QString &action, int pid, const QString &name, const QString &result) {
    QMutexLocker lock(&writeMutex);

    const QString path = auditLogPath();
    const QString dir = QFileInfo(path).absolutePath();
    const bool newDir = !QFileInfo::exists(dir);
    if (!QDir().mkpath(dir)) {
        return false;
    }
    if (newDir) {
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    if (QFileInfo(path).size() > MaxLogBytes) {
        QFile::remove(path + ".1");
        QFile::rename(path, path + ".1");
    }

    QFile file(path);
    const bool newFile = !file.exists();
    if (!file.open(QIODevice::Append | QIODevice::Text)) {
        return false;
    }
    if (newFile) {
        // Process names and PIDs of the user's activity: only the owner may read them.
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }

    AuditEntry entry;
    entry.time = QDateTime::currentDateTime();
    entry.user = qEnvironmentVariable("USER");
    entry.action = action;
    entry.pid = pid;
    entry.name = name;
    entry.result = result;

    const QJsonObject json{
        {"time",   entry.time.toOffsetFromUtc(entry.time.offsetFromUtc()).toString(Qt::ISODate)}, // with +02:00
        {"user",   entry.user},
        {"action", entry.action},
        {"pid",    entry.pid},
        {"name",   entry.name},
        {"result", entry.result},
    };
    const QByteArray line = QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
    const bool ok = file.write(line) == line.size() && file.flush();
    file.close();
    lock.unlock();

    if (ok) {
        emit AuditLog::instance().written(entry);
    }
    return ok;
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
    const QJsonObject o = doc.object();
    entry.time = QDateTime::fromString(o.value("time").toString(), Qt::ISODate);
    entry.user = o.value("user").toString();
    entry.action = o.value("action").toString();
    entry.pid = o.value("pid").toInt();
    entry.name = o.value("name").toString();
    entry.result = o.value("result").toString();
    return entry.time.isValid() && !entry.action.isEmpty();
}
