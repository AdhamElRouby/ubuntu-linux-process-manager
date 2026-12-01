#include "ProcessActions.h"

#include "SignalCatalog.h"

#include <QByteArray>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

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

bool readStartTime(pid_t pid, quint64 *startTime, int *errorNumber) {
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
    const qsizetype closeParen = data.lastIndexOf(')');
    if (closeParen < 0 || closeParen + 1 >= data.size()) {
        *errorNumber = EIO;
        return false;
    }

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

    quint64 actualStartTime = 0;
    if (!readStartTime(expected.pid, &actualStartTime, errorNumber)) {
        *errorMessage = QString("Could not verify PID %1: %2")
            .arg(expected.pid)
            .arg(QString::fromLocal8Bit(std::strerror(*errorNumber)));
        return false;
    }

    if (actualStartTime != expected.startTime) {
        *errorMessage = QString(
            "PID %1 no longer refers to the process that was selected. "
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
    if (expected.pid <= 1)
        return refused("Actions on PID 1 and invalid PIDs are blocked.");
    if (expected.pid == ::getpid())
        return refused("Actions on LPM itself are blocked.");

    // check if the syscalls "pidfd_open" and "pidfd_send_signal" are available at compile time
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
    // pidfd_open returns a stable kernel reference. we then
    // check that this reference is for the start time captured.
    const long rawFd = ::syscall(SYS_pidfd_open, expected.pid, 0);
    if (rawFd < 0) {
        return failure("Opening a pidfd", errno);
    }
    FileDescriptor pidfd(static_cast<int>(rawFd));
    quint64 actualStartTime = 0;
    int identityError = 0;
    if (!readStartTime(expected.pid, &actualStartTime, &identityError)) {
        return failure("Verifying the selected process", identityError);
    }
    if (actualStartTime != expected.startTime) {
        return refused("This PID now belongs to a different process. No signal was sent.");
    }

    // pidfd_send_signal targets the process referred to by pidfd. if it exited
    // after the check above, this returns ESRCH instead of signaling a reused PID.
    if (::syscall(SYS_pidfd_send_signal, pidfd.get(), signal, nullptr, 0) < 0) {
        return failure("Sending the signal", errno);
    }

    return {
        true, 0,
        QString("Signal %1 was sent to PID %2. Signal acceptance does not "
                "prove that the process has exited.").arg(signal).arg(expected.pid)
    };
#else
    // silence "unused parameter" warnings
    Q_UNUSED(expected);
    Q_UNUSED(signal);
    return refused(
        "This build lacks pidfd syscall definitions. Signal action was not run.");
#endif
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
    return {
        true, 0,
        QString("Nice value for PID %1 was set to %2.").arg(expected.pid).arg(niceValue)
    };
}
