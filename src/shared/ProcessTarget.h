#pragma once

#include "ProcessInfo.h"

#include <QString>
#include <QVector>

// A ProcessTarget describes what a ControlWindow is displaying
// and what future actions will operate on.
struct ProcessTarget {

    // Enums
    enum class Kind {
        SingleProcess,
        ApplicationGroup
    };

    // Attributes
    QString displayName;
    QVector<ProcessInfo> processes;
    Kind kind = Kind::SingleProcess;
    QString appKey;   // ApplicationGroup only: AppGroup::key (cgroup path)

    // Methods
    bool isGroup() const {
        return kind == Kind::ApplicationGroup;
    }

    bool isValid() const {
        if (displayName.trimmed().isEmpty() || processes.isEmpty()) {
            return false;
        }
        return isGroup() || processes.size() == size_t(1);
    }

};