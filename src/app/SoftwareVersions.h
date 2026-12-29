#pragma once
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVariantMap>

namespace SoftwareVersions {
// Call from a diagnostics worker. Reads file metadata without loading vendor DLLs.
QJsonObject installed(const QMap<QString, QString> &knownPaths);
bool matchesInstalledProduct(const QString &name, const QString &product);
// Local wizard only. No executable paths or credentials leave this probe.
QVariantMap wizardModules();
QVariantMap obsWebSocketSettings(const QString &folder);
} // namespace SoftwareVersions
