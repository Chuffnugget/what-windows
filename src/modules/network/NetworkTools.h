#pragma once
#include <QJsonArray>
#include <QJsonObject>

namespace NetworkTools {
bool validTarget(const QString &target);
QJsonObject connectivity();
QJsonObject check(const QString &target, bool ping);
QJsonArray readings(const QJsonObject &state, const QJsonObject &probe);
}
