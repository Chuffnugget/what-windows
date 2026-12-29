#pragma once
#include "SettingsStore.h"
#include <QFile>
#include <QJsonObject>
#include <QSettings>

namespace ConfigurationFile {
constexpr qint64 maximumBytes = 32 * 1024 * 1024;

struct Result {
    QJsonObject values;
    QString error;
    QString preview;
    QString preferencesPreview;
    bool retiredOnly = false;
};

bool permission(const QString &key);
QJsonObject forImport(const QJsonObject &values, bool includePermissions);
QJsonObject snapshot(QSettings &settings, QString *error = nullptr);
QByteArray encode(const QJsonObject &values);
Result decode(const QByteArray &data);
// A truncated YAML document can still parse successfully. Both settings and
// standalone Desktop profiles require a complete read before parsing.
inline QString readComplete(QFile &file, QByteArray &bytes, qint64 limit = maximumBytes) {
    bytes.clear();
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    return SettingsStore::readComplete(file, bytes, limit);
}
Result read(const QString &path, bool buildPreview = true);
QString write(const QString &path, const QByteArray &data);
QString applyPending(QSettings &settings);
} // namespace ConfigurationFile
