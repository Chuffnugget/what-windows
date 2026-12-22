#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QMap>
#include <functional>

namespace Displays {
// Layouts store logical monitor identities, never boot-specific adapter LUIDs.
QJsonObject query(bool includeSpecifications = false);
// Worker-only mapping. GDI source names are transient and must never be published.
QMap<QString, QString> activeSources(QJsonArray &monitors);
QJsonArray layout(const QJsonObject &state);
QString validateLayout(const QJsonArray &layout);
QJsonObject edit(const QJsonObject &state, const QJsonObject &args);
QString validateAndApply(const std::function<bool()> &cancelled,
                         const std::function<QString(bool validateOnly)> &configure);
QString apply(const QJsonArray &layout, const std::function<bool()> &cancelled);
bool matches(const QJsonArray &wanted, const QJsonArray &actual);
QJsonArray readings(const QJsonObject &state);
} // namespace Displays
