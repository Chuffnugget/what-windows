#pragma once
#include <QObject>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QThread>
#include <QTimer>
#include <QVariantMap>
#include <memory>

class DesktopSettingsStore : public QObject
{
    Q_OBJECT
public:
    explicit DesktopSettingsStore(QObject *parent = nullptr, const QString &dataDirectory = {});
    ~DesktopSettingsStore() override;
    bool save(const QString &key, const QVariant &value);
    QVariant load(const QString &key, const QVariant &fallback = {}) const;
    QString settingsFilePath() const;
    QString profilesDirPath() const;
    static QString sanitizeProfileName(const QString &name);
    QString canonicalProfileName(const QString &name) const;
    QString profileFilePathForName(const QString &name) const;
    QStringList listProfiles() const;
    bool saveProfile(const QString &name, const QVariantMap &document);
    bool queueProfileSave(const QString &name, const QVariantMap &document);
    QVariantMap loadProfile(const QString &name);
    QVariantMap cachedProfile(const QString &name) const { return documents_.value(name); }
    bool deleteProfile(const QString &name);
    QVariantMap activeProfileSettings() const { return profileMap_; }
    QString currentProfileName() const { return currentProfile_; }
    bool configurationReadable() const { return !readOnly_; }
    QString lastError() const { return lastError_; }
    bool flushPendingWrites();

signals:
    void changed(const QString &key, const QVariant &value);
    void profileAboutToChange(const QString &oldName, const QString &newName);
    void persistenceError(const QString &message);

private:
    friend class ChuffHudTests;
    static bool isGlobalKey(const QString &key);
    static QVariantMap profileDefaults();
    bool ensureProfile(const QString &name);
    bool switchCurrentProfile(const QString &name);
    bool storeDocument(const QString &name, const QVariantMap &document, bool commitNow);
    bool saveGlobal(const QVariantMap &settings);
    void dispatchPendingWrites();
    void reportError(const QString &message);
    void loadSettingsFromDisk();

    QString dataDirectory_;
    QVariantMap globalMap_;
    QVariantMap profileMap_;
    QHash<QString, QVariantMap> documents_;
    QSet<QString> pending_;
    QString currentProfile_ = QStringLiteral("default");
    QString lastError_;
    bool readOnly_ = false;
    QTimer saveTimer_;
    QThread writerThread_;
    QObject *writer_ = nullptr;
    QMutex writeQueueMutex_;
    QHash<QString, QVariantMap> queuedDocuments_;
    // Only touched by the writer thread, including the flush barrier.
    std::shared_ptr<QHash<QString, QString>> writeErrors_;
};
