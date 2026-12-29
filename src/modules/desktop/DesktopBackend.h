#pragma once
#include <QObject>
#include <QFuture>
#include <QCache>
#include <QJsonObject>
#include <QJsonArray>
#include "DesktopIconLibrary.h"
#include "DesktopHomeAssistant.h"
#include <QColor>
#include <QFont>
#include <QUrl>
#include <QString>
#include <QVariant>
#include <QStringList>
#include <QVariantMap>

class DesktopSettingsStore;

class DesktopBackend : public QObject {
    Q_OBJECT
    Q_PROPERTY(DesktopIconLibrary* iconLibrary READ iconLibrary CONSTANT)
    Q_PROPERTY(DesktopHomeAssistant* homeAssistant READ homeAssistant CONSTANT)
    Q_PROPERTY(QVariantList widgetCatalogue READ widgetCatalogue CONSTANT)
    Q_PROPERTY(QVariantMap displays READ displays NOTIFY displaysChanged)
    Q_PROPERTY(int maximumWidgets READ maximumWidgets CONSTANT)
    Q_PROPERTY(QVariantList importSources READ importSources NOTIFY importSourcesChanged)
    Q_PROPERTY(QColor accentColor READ accentColor NOTIFY accentColorChanged)
    Q_PROPERTY(QUrl widgetSettingsFile READ widgetSettingsFile CONSTANT)
    Q_PROPERTY(QStringList profileNames READ listProfiles NOTIFY profilesChanged)
    Q_PROPERTY(bool transferBusy READ transferBusy NOTIFY transferBusyChanged)
    Q_PROPERTY(int maximumProfileNameLength READ maximumProfileNameLength CONSTANT)
    Q_PROPERTY(QString lastError READ lastError NOTIFY persistenceError)
    Q_PROPERTY(bool configurationReadable READ configurationReadable CONSTANT)

public:
    explicit DesktopBackend(QObject* parent=nullptr, const QString &dataDirectory = {}, DesktopHomeAssistant *homeAssistant = nullptr);
    DesktopHomeAssistant *homeAssistant() const { return homeAssistant_; }


    DesktopIconLibrary *iconLibrary() { return &iconLibrary_; }
    QVariantList widgetCatalogue() const;
    QVariantMap displays() const { return displays_; }
    void setDisplays(const QVariantMap &value) {
        if (value == displays_) return;
        displays_ = value;
        emit displaysChanged();
    }
    Q_INVOKABLE void localDisplayCommand(const QVariantMap &arguments) {
        if (arguments.value("operation") == QStringLiteral("ddc"))
            emit monitorCommand(arguments);
    }
    int maximumWidgets() const;
    Q_INVOKABLE bool acceptsDocument(const QUrl &url) const;
    Q_INVOKABLE QVariantMap linkDocument(const QUrl &url) const;
    Q_INVOKABLE QVariantMap chooseDocument() const;
    Q_INVOKABLE QString requestDocument(const QString &reference, int page, const QFont &worksheetFont = QFont());
    Q_INVOKABLE void cancelDocument(const QString &request);
    Q_INVOKABLE QString widgetYaml(const QVariantMap &widget) const;
    Q_INVOKABLE QString entityDataYaml(const QVariantMap &data) const;
    Q_INVOKABLE QVariantMap parseWidgetYaml(const QString &text) const;
    Q_INVOKABLE QVariantMap requestLovelaceYaml(const QString &text);
    Q_INVOKABLE QString encodeLovelaceAsync(const QJsonObject &document);
    Q_INVOKABLE void cancelLovelaceYaml(const QString &ticket);
    Q_INVOKABLE QVariantMap parseLovelaceYaml(const QString &text) const;
    Q_INVOKABLE QString lovelaceYaml(const QJsonObject &document) const;
    Q_INVOKABLE QJsonArray lovelaceViews(const QJsonObject &document) const;
    Q_INVOKABLE QStringList lovelaceButtonReadings(const QJsonObject &fields) const;
    QVariantList importSources() const { return importSources_; }
    QColor accentColor() const;

    // Existing API used by current QML
    Q_INVOKABLE bool saveSetting(const QString& key, const QVariant& value);
    Q_INVOKABLE QVariant loadSetting(const QString& key, const QVariant& def=QVariant()) const;

    // NEW: snapshot of active profile settings (all non-global keys)
    Q_INVOKABLE QVariantMap currentProfileSettings() const;

    QUrl widgetSettingsFile() const;
    QString lastError() const;
    bool configurationReadable() const;
    Q_INVOKABLE bool flushPendingWrites();
    Q_INVOKABLE void requestCloseFlush();
    QFuture<bool> flushForExport();
    Q_INVOKABLE bool queueProfileSave(const QString &name, const QVariantMap &document);

    // Profiles API (stored as *.yaml in app data)
    Q_INVOKABLE QString profilesDir() const;
    Q_INVOKABLE QString sanitizeProfileName(const QString &name) const;
    Q_INVOKABLE QStringList listProfiles() const;
    Q_INVOKABLE bool saveProfile(const QString& profileName, const QVariantMap& profileData);
    Q_INVOKABLE QVariantMap loadProfile(const QString& profileName) const;
    Q_INVOKABLE bool selectProfile(const QString &name);
    Q_INVOKABLE void rejectProfileChange();
    Q_INVOKABLE bool deleteProfile(const QString& profileName);

    bool transferBusy() const { return transferBusy_; }
    int maximumProfileNameLength() const;
    Q_INVOKABLE bool duplicateProfile(const QString &source, const QString &name, bool rename = false);
    Q_INVOKABLE void exportProfile(const QString &name, QString path = {});
    Q_INVOKABLE void importProfile(QString path = {});
    Q_INVOKABLE void finishProfileImport(const QVariantMap &destinations);
    Q_INVOKABLE void cancelProfileImport();
signals:
    void displaysChanged();
    void monitorCommand(const QVariantMap &arguments);
    void lovelaceParsed(const QString &ticket, const QVariantMap &result);
    void documentReady(const QString &request, const QVariantMap &result);
    void importSourcesChanged();
    void profilesChanged();
    void transferBusyChanged();
    void transferResult(const QString &message, bool success);
    void profileSnapshotRequested();
    void profileAboutToChange(const QString &oldName, const QString &newName);
    void persistenceError(const QString &message);
    void closeFlushFinished(bool saved);

    void accentColorChanged();

    // lets QML react instantly when settings are changed (incl. by profile loads)
    void settingsChanged(const QString& key, const QVariant& value);

private:
    QVariantMap displays_;
    QString startLovelaceJob(const QString &text, const QJsonObject &document, bool encode);
    // Only the owning GUI thread touches the cache. Limit both large
    // dashboards and collections of small parsed card configurations.
    mutable QCache<QString, QVariantMap> parsedYaml_{3 * 1024 * 1024};
    QJsonObject pendingImport_;
    QVariantList importSources_;
    bool transferBusy_ = false;
    bool closePending_ = false;
    bool acceptImportedProfile(QJsonObject profile, QString &error);
    QString applyProfileCopy(QJsonObject profile, const QString &source, const QString &name, bool rename);
    DesktopIconLibrary iconLibrary_;
    DesktopHomeAssistant *homeAssistant_;
    DesktopSettingsStore* settings_ = nullptr;
};
