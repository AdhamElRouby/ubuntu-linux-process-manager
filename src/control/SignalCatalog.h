#pragma once

#include <QString>
#include <QVector>

struct SignalDefinition {
    int number;
    QString name;
    QString description;
};

const QVector<SignalDefinition>& supportedSignals();
