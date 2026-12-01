#include "SignalCatalog.h"

#include <QVector>
#include <csignal>

const QVector<SignalDefinition> &supportedSignals() {
    static const QVector<SignalDefinition> signals_{
        {
            SIGTERM,
            "SIGTERM",
            "Request graceful termination"
        },
        {
            SIGHUP,
            "SIGHUP",
            "Hang up or request configuration reload"
        },
        {
            SIGSTOP,
            "SIGSTOP",
            "Pause the process unconditionally"
        },
        {
            SIGCONT,
            "SIGCONT",
            "Resume a stopped process"
        },
        {
            SIGKILL,
            "SIGKILL",
            "Terminate the process unconditionally"
        }
    };

    return signals_;
}