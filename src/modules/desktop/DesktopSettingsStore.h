#pragma once
#include <QObject>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QThread>
#include <QTimer>
#include <QVariantMap>
#include <memory>
#include <utility>

class DesktopSettingsStore : public QObject
{
    Q_OBJECT
public:
    explicit DesktopSettingsStore(QObject *parent = nullptr, const QString &dataDirectory = {});
    ~DesktopSettingsStore() override;
    bool save(const QString &key, const QVariant &value);
    // Ordinary navigation applies immediately and persists on the serial
    // writer. Explicit save/default/rename operations still commit before use.
    bool selectProfile(const QString &name);
    void rejectProfileChange() { if (preparingSwitch_) switchRejected_ = true; }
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
    void requestFlush();

signals:
    void changed(const QString &key, const QVariant &value);
    void profileAboutToChange(const QString &oldName, const QString &newName);
    void persistenceError(const QString &message);
    void flushFinished(bool saved);

private:
    friend class ChuffHudTests;
    static bool isGlobalKey(const QString &key);
    static QVariantMap profileDefaults();
    bool ensureProfile(const QString &name);
    bool prepareProfileSwitch(const QString &name, bool navigation);
    bool switchCurrentProfile(const QString &name, bool navigation = false);
    bool storeDocument(const QString &name, const QVariantMap &document, bool commitNow);
    bool saveGlobal(const QVariantMap &settings);
    void dispatchPendingWrites();
    void retryFailedWrites(const QStringList &failedPaths);
    bool finishFlush(const QHash<QString, QString> &errors);
    void awaitQueuedWrites(bool retry);
    void enqueueWrite(const QString &path, const QVariantMap &document, bool selector = false);
    using ProfileStamp = std::pair<qint64, qint64>;
    static ProfileStamp profileStamp(const QString &path);
    void recordProfileStamp(const QString &path, ProfileStamp stamp, const QByteArray &digest);
    QString writeProfileLayout(const QString &path, const QVariantMap &document);
    void reportError(const QString &message);
    void loadSettingsFromDisk();

    QString dataDirectory_;
    QVariantMap globalMap_;
    QVariantMap profileMap_;
    QHash<QString, QVariantMap> documents_;
    QSet<QString> pending_;
    QString currentProfile_ = QStringLiteral("default");
    bool currentProfileLoaded_ = false;
    QString lastError_;
    bool readOnly_ = false;
    QTimer saveTimer_;
    QThread writerThread_;
    QObject *writer_ = nullptr;
    QMutex writeQueueMutex_;
    struct QueuedWrite {
        QVariantMap document;
        quint64 revision = 0;
        bool selector = false;
    };
    QHash<QString, QueuedWrite> queuedDocuments_;
    // Protected by writeQueueMutex_. A queued, writing or failed layout has no stamp.
    QHash<QString, ProfileStamp> cleanProfiles_;
    // Retain the last on-disk digest through queued edits and failed writes.
    QHash<QString, QByteArray> profileDigests_;
    // GUI thread only. A newer write to another profile cannot hide this one's error.
    QHash<QString, quint64> latestWrites_;
    quint64 writeRevision_ = 0;
    bool selectorPending_ = false;
    bool flushing_ = false;
    bool preparingSwitch_ = false;
    bool switchRejected_ = false;
    // Only touched by the writer thread, including the flush barrier.
    std::shared_ptr<QHash<QString, QString>> writeErrors_;
};
