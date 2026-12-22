#pragma once
#include <QSettings>

namespace SettingsStore {
// Read an already-open settings or profile device from the beginning.
QString readComplete(QIODevice &device, QByteArray &bytes, qint64 limit);
bool readSettings(QIODevice &device, QSettings::SettingsMap &settings);
// Write a valid profile when an import has no ordinary settings to persist.
bool writeEmptySettings(QIODevice &device);
// Read a single UTF-8 mapping containing ordinary scalar, list and map values.
QVariantMap parseYamlMapping(const QByteArray &bytes, QString &error);
QSettings::Format format();
// Prepare the YAML profile before any settings consumers or workers are started.
QString profilePath(const QString &directory, bool testing = false);
} // namespace SettingsStore
