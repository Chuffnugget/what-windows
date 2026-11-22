#pragma once
#include <QSettings>

namespace SettingsStore {
// Read a single UTF-8 mapping containing ordinary scalar, list and map values.
QVariantMap parseYamlMapping(const QByteArray &bytes, QString &error);
QSettings::Format format();
// Prepare the YAML profile before any settings consumers or workers are started.
QString profilePath(const QString &directory, bool testing = false);
} // namespace SettingsStore
