#pragma once
#include <QVariantMap>
#include <QStringList>
#include <functional>

// Public Windows endpoint controls and BEACN's saved Live Profile. These are
// independent of the app's native interface and never dispatch a mixer command.
namespace BeacnAudio {
QString endpointName(const QString &adapter, const QString &description, bool capture);
QVariantList endpoints();
QStringList windowsDefaults();
bool setEndpoint(const QString &control, const QVariant &value, const std::function<bool()> &permitted);
QVariantMap profile(const QString &appData, const QString &mixerDirectory);
QVariantMap currentProfile();
void addToSnapshot(QVariantMap &snapshot, const QVariantList &audio, const QVariantMap &profile,
                   const QStringList &defaults);
}
