#pragma once

#include <QString>

struct SignalDefinition {
    int number;
    QString name;
    QString description;
};

const QVector<SignalDefinition>& supportedSignals();