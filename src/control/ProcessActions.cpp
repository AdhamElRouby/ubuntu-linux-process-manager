#include "ProcessActions.h"

#include "SignalCatalog.h"

#include <QByteArray>
#include <QList>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

namespace {

// owns one Linux file descriptor. the destructor runs on every return path,
// preventing leaked pidfds after failed checks or syscalls.
class FileDescriptor final {
public:
    explicit FileDescriptor(int fd = -1) : fd_(fd) {}
    ~FileDescriptor() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }

    FileDescriptor(const FileDescriptor &) = delete;
    FileDescriptor &operator=(const FileDescriptor &) = delete;

    int get() const { return fd_; }
    int release() {
        const int fd = fd_;
        fd_ = -1; // avoid closing the pidfd when FD is destroyed
        return fd;
    }

private:
    int fd_;
};

ActionResult failure(const QString &operation, int errorNumber) {
    return {
        false,
        errorNumber,
        QString("%1 failed: %2")
            .arg(operation)
            .arg(QString::fromLocal8Bit(std::strerror(errorNumber)))
    };
}

ActionResult refused(const QString &message) {
    return {false, 0, message};
}

bool readProcessIdentity(pid_t pid, QString *name, quint64 *startTime, int *errorNumber) {
    const QByteArray path = QString("/proc/%1/stat").arg(pid).toLocal8Bit();
    const int fd = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        *errorNumber = errno;
        return false;
    }
    FileDescriptor statFile(fd);

    char buffer[4096];
    const ssize_t bytesRead = ::read(statFile.get(), buffer, sizeof(buffer));
    if (bytesRead < 0) {
        *errorNumber = errno;
        return false;
    }
    if (bytesRead == 0 || bytesRead == static_cast<ssize_t>(sizeof(buffer))) {
        *errorNumber = EIO;
        return false;
    }
    const QByteArray data(buffer, static_cast<qsizetype>(bytesRead));
    const qsizetype openParen = data.indexOf('(');
    const qsizetype closeParen = data.lastIndexOf(')');
    if (openParen < 0 || closeParen <= openParen || closeParen + 1 >= data.size()) {
        *errorNumber = EIO;
        return false;
    }

    *name = QString::fromUtf8(data.mid(openParen + 1, closeParen - openParen - 1));

    const QList<QByteArray> fields =
        data.mid(closeParen + 1).simplified().split(' ');
    constexpr qsizetype startTimeOffset = 19;
    if (fields.size() <= startTimeOffset) {
        *errorNumber = EIO;
        return false;
    }

    bool ok = false;
    const qulonglong parsed = fields.at(startTimeOffset).toULongLong(&ok);
    if (!ok) {
        *errorNumber = EIO;
        return false;
    }

    *startTime = static_cast<quint64>(parsed);
    *errorNumber = 0;
    return true;
}

bool signalIsSupported(int signal) {
    for (const SignalDefinition &definition : supportedSignals()) {
        if (definition.number == signal) {
            return true;
        }
    }
    return false;
}

} // namespace

VerifiedProcess::VerifiedProcess(int pidfd, ProcessInfo snapshot)
    : pidfd_(pidfd), snapshot_(std::move(snapshot)) {}

VerifiedProcess::~VerifiedProcess() {
    if (pidfd_ >= 0) {
        ::close(pidfd_);
    }
}

ActionResult VerifiedProcess::sendSignal(int signal) const {
#if defined(SYS_pidfd_send_signal)
    if (!signalIsSupported(signal)) {
        return refused("The selected signal is not in LPM's supported signal list.");
    }
    if (::syscall(SYS_pidfd_send_signal, pidfd_, signal, nullptr, 0) < 0) {
        return failure("Sending the signal", errno);
    }
    return {true, 0, QString("Signal %1 was accepted for PID %2.").arg(signal).arg(snapshot_.pid)};
#else
    Q_UNUSED(signal);
    return refused("This build lacks pidfd_send_signal syscall definitions.");
#endif
}

bool VerifiedProcess::checkAlive(bool *alive, QString *error) const {
    if (!alive) {
        if (error) *error = "No liveness result destination was supplied.";
        return false;
    }

    pollfd descriptor{};
    descriptor.fd = pidfd_;
    descriptor.events = POLLIN;
    const int result = ::poll(&descriptor, 1, 0); // never block the UI thread
    if (result < 0) {
        if (error) *error = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    *alive = result == 0;
    if (error) error->clear();
    return true;
}

std::unique_ptr<VerifiedProcess> ProcessActions::openVerified(
    const ProcessInfo &expected, QString *errorMessage) {
#if defined(SYS_pidfd_open)
    if (expected.pid <= 1 || expected.pid == ::getpid()) {
        if (errorMessage) *errorMessage = "This PID is blocked by LPM policy.";
        return nullptr;
    }

    const long rawFd = ::syscall(SYS_pidfd_open, expected.pid, 0);
    if (rawFd < 0) {
        if (errorMessage) {
            *errorMessage = QString("Could not open a process handle: %1").arg(QString::fromLocal8Bit(std::strerror(errno)));
        }
        return nullptr;
    }

    FileDescriptor candidate(static_cast<int>(rawFd));
    QString actualName;
    quint64 actualStartTime = 0;
    int identityError = 0;
    if (!readProcessIdentity(expected.pid, &actualName, &actualStartTime, &identityError)) {
        if (errorMessage) {
            *errorMessage = QString("Process identity verification failed for PID %1: %2")
                                .arg(expected.pid)
                                .arg(QString::fromLocal8Bit(std::strerror(identityError)));
        }
        return nullptr;
    }
    if (actualStartTime != expected.startTime || actualName != expected.name) {
        if (errorMessage) {
            *errorMessage = "Process identity verification failed: the PID no longer matches "
                            "the selected process. No signal was sent.";
        }
        return nullptr;
    }

    const int ownedFd = candidate.release();
    if (errorMessage) errorMessage->clear();
    return std::unique_ptr<VerifiedProcess>(
        new VerifiedProcess(ownedFd, expected));
#else
    Q_UNUSED(expected);
    if (errorMessage) *errorMessage = "This build does not provide pidfd_open.";
    return nullptr;
#endif
}

bool ProcessActions::isExpectedProcess(const ProcessInfo &expected, QString *errorMessage, int *errorNumber) {
    if (expected.pid <= 1) {
        *errorMessage = "Actions on PID 1 and invalid PIDs are blocked.";
        *errorNumber = 0;
        return false;
    }
    if (expected.pid == ::getpid()) {
        *errorMessage = "Actions on LPM itself are blocked.";
        *errorNumber = 0;
        return false;
    }

    QString actualName;
    quint64 actualStartTime = 0;
    if (!readProcessIdentity(expected.pid, &actualName, &actualStartTime, errorNumber)) {
        *errorMessage = QString("Process identity verification failed for PID %1: %2")
            .arg(expected.pid)
            .arg(QString::fromLocal8Bit(std::strerror(*errorNumber)));
        return false;
    }

    if (actualStartTime != expected.startTime || actualName != expected.name) {
        *errorMessage = QString(
            "Process identity verification failed: PID %1 no longer matches the selected process. "
            "No action was taken.").arg(expected.pid);
        *errorNumber = 0;
        return false;
    }

    *errorNumber = 0;
    return true;
}

ActionResult ProcessActions::sendSignal(const ProcessInfo &expected, int signal) {
    if (!signalIsSupported(signal))
        return refused("The selected signal is not in LPM's supported signal list.");
    QString error;
    std::unique_ptr<VerifiedProcess> process = openVerified(expected, &error);
    if (!process) {
        return refused(error);
    }
    return process->sendSignal(signal);
}

ActionResult ProcessActions::changeNice(const ProcessInfo &expected, int niceValue) {
    if (niceValue < -20 || niceValue > 19)
        return refused("Nice value must be between -20 and 19.");
    if (expected.pid <= 1)
        return refused("Changing the priority of PID 1 is blocked.");

    QString identityErrorMessage;
    int identityErrorNumber = 0;
    if (!isExpectedProcess(expected, &identityErrorMessage, &identityErrorNumber)) {
        return {false, identityErrorNumber, identityErrorMessage};
    }
    // setpriority() only accepts a PID. there is no pidfd variant, so the
    // identity check above narrows but cannot remove the PID
    // reuse race between this check and the kernel call.
    if (::setpriority(PRIO_PROCESS, static_cast<id_t>(expected.pid), niceValue) < 0) {
        return failure("Changing the nice value", errno);
    }

    // -1 is a valid nice value. Clear errno to distinguish it from getpriority
    // failing, and do not turn a successful setpriority into a false failure.
    errno = 0;
    const int actualNice = ::getpriority(PRIO_PROCESS,
                                         static_cast<id_t>(expected.pid));
    const int readError = errno;
    if (actualNice == -1 && readError != 0) {
        return {
            true, 0,
            QString("The nice change to %1 was accepted for PID %2, but the result "
                    "could not be read back: %3").arg(niceValue).arg(expected.pid).arg(QString::fromLocal8Bit(std::strerror(readError)))
        };
    }

    // getpriority() uses a numeric PID too. Recheck before reporting that value
    // as belonging to the originally selected process.
    QString postCheckMessage;
    int postCheckError = 0;
    if (!isExpectedProcess(expected, &postCheckMessage, &postCheckError)) {
        return {
            true, 0,
            QString("The nice change was accepted, but the selected process could "
                    "not be re-verified afterward: %1").arg(postCheckMessage)
        };
    }

    return {
        true, 0,
        QString("Nice value for PID %1 is now %2.").arg(expected.pid).arg(actualNice)
    };
}
