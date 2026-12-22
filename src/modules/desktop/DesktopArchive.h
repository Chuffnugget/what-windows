#pragma once
#include <QJsonObject>
#include <QVariantList>
#include <QString>
class QSettings;

// Portable layout data only; no arbitrary archive paths or WHAT credentials.
namespace DesktopArchive {
constexpr qint64 maximumBytes = 16 * 1024 * 1024;
constexpr int maximumWidgets = 512;
// NTFS filenames allow 255 characters, including the ".yaml" suffix.
constexpr int maximumProfileNameLength = 250;
bool validProfileName(const QString &name);
bool validWidgetId(const QString &id);
bool supportedProfileVersion(const QJsonObject &document);
bool validWidgetBindings(const QString &kind, const QJsonObject &settings);
QVariantList widgetCatalogue();
QJsonObject widgetStates(const QJsonObject &profile, const QString &name, QSettings &legacy, bool includeDefaults);
QVariantList importSources(const QJsonObject &profile);
QJsonObject remapImportedProfile(QJsonObject profile, const QVariantMap &destinations,
                                 const QVariantList &installations, QString &error);
bool valid(const QJsonObject &bundle);
QJsonObject withoutDocumentLinks(QJsonObject bundle);
QJsonObject captureProfile(const QString &directory, const QString &name, QString &error);
QJsonObject capture(const QString &directory, QString &error);
QString prepare(const QString &directory, const QJsonObject &bundle);
QJsonObject readProfile(const QString &path, QString &error);
QString writeProfile(const QString &path, const QJsonObject &profile);
}
