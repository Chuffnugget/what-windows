#include "DesktopSettingsStore.h"
#include "DesktopArchive.h"
#include "DesktopLayoutYaml.h"
#include "app/ConfigurationFile.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace {
bool readDocument(const QString &path, QVariantMap &result, QString &error)
{
    QFile file(path);
    QByteArray bytes;
    const auto failure = ConfigurationFile::readComplete(file, bytes, QByteArray::maxSize());
    if (!failure.isEmpty()) {
        error = QStringLiteral("Cannot read %1: %2").arg(path, failure);
        return false;
    }
    QJsonParseError parseError;
    const auto json = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !json.isObject()) {
        error = QStringLiteral("Invalid profile/configuration %1: %2. The file has been preserved.")
                    .arg(path, parseError.errorString());
        return false;
    }
    result = json.object().toVariantMap();
    return true;
}

QString writeDocument(const QString &path, const QVariantMap &document)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return QStringLiteral("Cannot create directory for %1").arg(path);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QStringLiteral("Cannot save %1: %2").arg(path, file.errorString());
    const auto bytes = QJsonDocument::fromVariant(document).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
    }
    if (!file.commit())
        return QStringLiteral("Cannot commit %1: %2").arg(path, file.errorString());
    return {};
}

bool validProfile(const QVariantMap &document)
{
    const auto json = QJsonObject::fromVariantMap(document);
    return json.value(QStringLiteral("settings")).isObject()
        && json.value(QStringLiteral("widgets")).isArray()
        && DesktopArchive::supportedProfileVersion(json);
}

QString writeLayout(const QString &path, const QVariantMap &document)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return QStringLiteral("Cannot create directory for %1").arg(path);
    const auto layout = DesktopLayoutYaml::profileDocument(QJsonObject::fromVariantMap(document));
    QString error;
    DesktopLayoutYaml::decodeProfile(layout, error);
    return error.isEmpty() ? DesktopLayoutYaml::write(path, layout) : error;
}
}

DesktopSettingsStore::DesktopSettingsStore(QObject *parent, const QString &dataDirectory)
    : QObject(parent),
      dataDirectory_(dataDirectory.isEmpty()
          ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : dataDirectory),
      writer_(new QObject), writeErrors_(std::make_shared<QHash<QString, QString>>())
{
    writer_->moveToThread(&writerThread_);
    connect(&writerThread_, &QThread::finished, writer_, &QObject::deleteLater);
    writerThread_.start();
    saveTimer_.setSingleShot(true);
    saveTimer_.setInterval(250);
    connect(&saveTimer_, &QTimer::timeout, this, &DesktopSettingsStore::dispatchPendingWrites);
    loadSettingsFromDisk();
}

DesktopSettingsStore::~DesktopSettingsStore()
{
    flushPendingWrites();
    writerThread_.quit();
    writerThread_.wait();
}

void DesktopSettingsStore::reportError(const QString &message)
{
    lastError_ = message;
    emit persistenceError(message);
}

QString DesktopSettingsStore::settingsFilePath() const
{ return QDir(dataDirectory_).filePath(QStringLiteral("global.yaml")); }

QString DesktopSettingsStore::profilesDirPath() const
{ return QDir(dataDirectory_).filePath(QStringLiteral("profiles")); }

QString DesktopSettingsStore::sanitizeProfileName(const QString &name)
{
    QString value = name.trimmed();
    value.replace(QRegularExpression(QStringLiteral(R"([^A-Za-z0-9 _-])")), QStringLiteral("_"));
    return value.isEmpty() ? QStringLiteral("default") : value;
}

QString DesktopSettingsStore::profileFilePathForName(const QString &name) const
{ return QDir(profilesDirPath()).filePath(sanitizeProfileName(name) + QStringLiteral(".yaml")); }

QString DesktopSettingsStore::canonicalProfileName(const QString &name) const
{
    const auto safe = sanitizeProfileName(name);
#ifdef Q_OS_WIN
    // Windows filenames are case-insensitive; the in-memory identity must agree.
    if (safe.compare(QStringLiteral("default"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("default");
    for (auto it = documents_.cbegin(); it != documents_.cend(); ++it)
        if (it.key().compare(safe, Qt::CaseInsensitive) == 0) return it.key();
    for (const auto &existing : listProfiles())
        if (existing.compare(safe, Qt::CaseInsensitive) == 0) return existing;
#endif
    return safe;
}

bool DesktopSettingsStore::isGlobalKey(const QString &key)
{ return key == QStringLiteral("profile.default") || key == QStringLiteral("profile.current"); }
QVariantMap DesktopSettingsStore::profileDefaults()
{
    // Seed defaults so missing keys don't produce weird values.
    return QVariantMap{
                       { QStringLiteral("ui.accent"), QStringLiteral("blue") },
                       { QStringLiteral("ui.refresh"), 1000 },

                       { QStringLiteral("board.snapToGrid"), true },
                       { QStringLiteral("board.gridSize"), 20 },
                       { QStringLiteral("board.defaultZoom"), 1.0 },

                       { QStringLiteral("board.smoothZoom"), true },
                       { QStringLiteral("board.smoothZoomMs"), 90 },
                       { QStringLiteral("board.zoomSensitivity"), 1.0 },

                       { QStringLiteral("board.zoomCoalesceWheel"), true },
                       
                       { QStringLiteral("board.zoomHideHudWhileZooming"), false },

                       { QStringLiteral("board.gridBgHex"), QStringLiteral("#10151e") },
                       { QStringLiteral("board.gridBgAlpha"), 0.6 },

                       { QStringLiteral("board.gridMinorHex"), QStringLiteral("#16212b") },
                       { QStringLiteral("board.gridMinorAlpha"), 1.0 },

                       { QStringLiteral("board.gridMajorHex"), QStringLiteral("#273343") },
                       { QStringLiteral("board.gridMajorAlpha"), 1.0 },
                       };
}


QVariant DesktopSettingsStore::load(const QString &key, const QVariant &fallback) const
{ return (isGlobalKey(key) ? globalMap_ : profileMap_).value(key, fallback); }

bool DesktopSettingsStore::save(const QString &key, const QVariant &value)
{
    if (readOnly_) {
        reportError(QStringLiteral("Configuration is unreadable. Repair it before saving changes."));
        return false;
    }
    if (key == QStringLiteral("profile.current"))
        return switchCurrentProfile(value.toString());
    if (load(key) == value)
        return true;
    if (isGlobalKey(key)) {
        const auto name = canonicalProfileName(value.toString());
        if (!ensureProfile(name)) return false;
        auto next = globalMap_;
        next.insert(key, name);
        if (!saveGlobal(next)) return false;
        emit changed(key, name);
    } else {
        if (!ensureProfile(currentProfile_)) return false;
        profileMap_.insert(key, value);
        documents_[currentProfile_].insert(QStringLiteral("settings"), profileMap_);
        pending_.insert(currentProfile_);
        saveTimer_.start();
        emit changed(key, value);
    }
    return true;
}

QVariantMap DesktopSettingsStore::loadProfile(const QString &name)
{
    const auto safe = canonicalProfileName(name);
    if (documents_.contains(safe)) return documents_.value(safe);
    QString error;
    const auto path = profileFilePathForName(safe);
    auto document = DesktopLayoutYaml::readLocalProfile(path, error).toVariantMap();
    if (!error.isEmpty()) {
        reportError(QStringLiteral("Cannot read %1: %2").arg(path, error));
        return {};
    }
    if (!validProfile(document)) {
        reportError(QStringLiteral("Unsupported or invalid profile %1. The file has been preserved.").arg(safe));
        return {};
    }
    QSettings legacy(QDir(profilesDirPath()).absoluteFilePath("../widgets.ini"), QSettings::IniFormat);
    const auto states = DesktopArchive::widgetStates(QJsonObject::fromVariantMap(document), safe, legacy, false);
    if (!states.isEmpty()) document["widgetState"] = states.toVariantMap();
    auto settings = profileDefaults();
    auto saved = document.value(QStringLiteral("settings")).toMap();
    // Carry the old factory grid palette forward to WHAT; preserve custom colours.
    const auto bgKey = QStringLiteral("board.gridBgHex");
    const auto minorKey = QStringLiteral("board.gridMinorHex");
    const auto majorKey = QStringLiteral("board.gridMajorHex");
    if (saved.value(bgKey).toString().compare(QStringLiteral("#2f2f2f"), Qt::CaseInsensitive) == 0
        && saved.value(minorKey).toString().compare(QStringLiteral("#3a3a3a"), Qt::CaseInsensitive) == 0
        && saved.value(majorKey).toString().compare(QStringLiteral("#444444"), Qt::CaseInsensitive) == 0) {
        saved[bgKey] = settings.value(bgKey);
        saved[minorKey] = settings.value(minorKey);
        saved[majorKey] = settings.value(majorKey);
    }
    for (auto it = saved.cbegin(); it != saved.cend(); ++it) settings.insert(it.key(), it.value());
    document.insert(QStringLiteral("settings"), settings);
    documents_.insert(safe, document);
    return document;
}

bool DesktopSettingsStore::ensureProfile(const QString &name)
{
    const auto safe = canonicalProfileName(name);
    if (!DesktopArchive::validProfileName(safe)) {
        reportError(QStringLiteral("Invalid Desktop profile name: %1").arg(safe));
        return false;
    }
    if (documents_.contains(safe)) return true;
    if (QFile::exists(profileFilePathForName(safe))) return !loadProfile(safe).isEmpty();
    if (readOnly_) return false;
    const QVariantMap document{
        {QStringLiteral("profile"), QVariantMap{{QStringLiteral("name"), safe}, {QStringLiteral("version"), 1}}},
        {QStringLiteral("settings"), profileDefaults()},
        {QStringLiteral("widgets"), QVariantList{}}
    };
    const auto error = writeLayout(profileFilePathForName(safe), document);
    if (!error.isEmpty()) { reportError(error); return false; }
    documents_.insert(safe, document);
    return true;
}

bool DesktopSettingsStore::storeDocument(const QString &name, const QVariantMap &document, bool commitNow)
{
    if (readOnly_ || !DesktopArchive::validProfileName(name) || !validProfile(document)) {
        reportError(QStringLiteral("Cannot save invalid profile %1.").arg(name));
        return false;
    }
    const auto path = profileFilePathForName(name);
    if (QFile::exists(path) && loadProfile(name).isEmpty()) return false;
    const auto widgetCount = document.value(QStringLiteral("widgets")).toList().size();
    // Existing oversized profiles must remain editable while the user reduces their size.
    if (widgetCount > DesktopArchive::maximumWidgets
        && widgetCount > documents_.value(name).value(QStringLiteral("widgets")).toList().size()) {
        reportError(tr("A Desktop profile can contain up to %1 widgets.").arg(DesktopArchive::maximumWidgets));
        return false;
    }
    auto next = document;
    auto metadata = next.value(QStringLiteral("profile")).toMap();
    metadata.insert(QStringLiteral("name"), name);
    metadata.insert(QStringLiteral("version"), 1);
    next.insert(QStringLiteral("profile"), metadata);
    // A rejected import or Save As has no editable board to repair. Commit it
    // before putting anything in the cache or the autosave retry queue.
    const bool creating = commitNow && !documents_.contains(name);
    if (creating) {
        if (!flushPendingWrites()) return false;
        const auto error = writeLayout(path, next);
        if (!error.isEmpty()) { reportError(error); return false; }
    }
    documents_.insert(name, next);
    if (name == currentProfile_) profileMap_ = next.value(QStringLiteral("settings")).toMap();
    if (creating) return true;
    pending_.insert(name);
    if (commitNow) return flushPendingWrites();
    saveTimer_.start();
    return true;
}

bool DesktopSettingsStore::queueProfileSave(const QString &name, const QVariantMap &document)
{
    return storeDocument(canonicalProfileName(name), document, false);
}

void DesktopSettingsStore::dispatchPendingWrites()
{
    saveTimer_.stop();
    const auto names = pending_;
    pending_.clear();
    for (const auto &name : names) {
        const auto path = profileFilePathForName(name);
        {
            QMutexLocker lock(&writeQueueMutex_);
            const bool scheduled = queuedDocuments_.contains(path);
            queuedDocuments_.insert(path, documents_.value(name));
            if (scheduled) continue;
        }
        const auto errors = writeErrors_;
        QMetaObject::invokeMethod(writer_, [this, path, errors] {
            QVariantMap document;
            {
                QMutexLocker lock(&writeQueueMutex_);
                document = queuedDocuments_.take(path);
            }
            const auto error = writeLayout(path, document);
            if (error.isEmpty()) errors->remove(path);
            else {
                errors->insert(path, error);
                QMetaObject::invokeMethod(this, [this, error] { reportError(error); }, Qt::QueuedConnection);
            }
        }, Qt::QueuedConnection);
    }
}

bool DesktopSettingsStore::flushPendingWrites()
{
    dispatchPendingWrites();
    // Retry failed snapshots on an explicit flush even when no setting changed.
    // The barrier also waits for any earlier asynchronous save before retrying it.
    QStringList failedPaths;
    QMetaObject::invokeMethod(writer_, [this, &failedPaths] {
        failedPaths = writeErrors_->keys();
    }, Qt::BlockingQueuedConnection);
    for (auto it = documents_.cbegin(); it != documents_.cend(); ++it)
        if (failedPaths.contains(profileFilePathForName(it.key()))) pending_.insert(it.key());
    dispatchPendingWrites();
    QStringList errors;
    QMetaObject::invokeMethod(writer_, [this, &errors] { errors = writeErrors_->values(); }, Qt::BlockingQueuedConnection);
    for (const auto &error : errors) reportError(error);
    return errors.isEmpty();
}

bool DesktopSettingsStore::saveProfile(const QString &name, const QVariantMap &document)
{
    return storeDocument(canonicalProfileName(name), document, true);
}

bool DesktopSettingsStore::saveGlobal(const QVariantMap &settings)
{
    const auto error = writeDocument(settingsFilePath(), {{QStringLiteral("settings"), settings}});
    if (!error.isEmpty()) { reportError(error); return false; }
    globalMap_ = settings;
    return true;
}

bool DesktopSettingsStore::switchCurrentProfile(const QString &name)
{
    const auto safe = canonicalProfileName(name);
    if (safe == currentProfile_) return true;
    if (!ensureProfile(safe)) return false;
    emit profileAboutToChange(currentProfile_, safe);
    dispatchPendingWrites();
    auto nextGlobal = globalMap_;
    nextGlobal.insert(QStringLiteral("profile.current"), safe);
    if (!saveGlobal(nextGlobal)) return false;
    const auto previous = profileMap_;
    currentProfile_ = safe;
    profileMap_ = documents_.value(safe).value(QStringLiteral("settings")).toMap();
    QSet<QString> keys;
    for (auto it = previous.cbegin(); it != previous.cend(); ++it) keys.insert(it.key());
    for (auto it = profileMap_.cbegin(); it != profileMap_.cend(); ++it) keys.insert(it.key());
    for (const auto &key : keys)
        if (previous.value(key) != profileMap_.value(key)) emit changed(key, profileMap_.value(key));
    emit changed(QStringLiteral("profile.current"), safe);
    return true;
}

QStringList DesktopSettingsStore::listProfiles() const
{
    QStringList names;
    const auto files = QDir(profilesDirPath()).entryList({QStringLiteral("*.yaml")}, QDir::Files, QDir::Name);
    for (const auto &file : files) {
        auto name = file.chopped(5);
#ifdef Q_OS_WIN
        if (name.compare(QStringLiteral("default"), Qt::CaseInsensitive) == 0)
            name = QStringLiteral("default");
#endif
        names.append(name);
    }
    return names;
}

bool DesktopSettingsStore::deleteProfile(const QString &name)
{
    const auto safe = canonicalProfileName(name);
    if (readOnly_ || safe == QStringLiteral("default")) return false;
    QString fallback = globalMap_.value(QStringLiteral("profile.default"), QStringLiteral("default")).toString();
    if (fallback == safe) fallback = QStringLiteral("default");
    if (!ensureProfile(fallback)) return false;
    if (currentProfile_ == safe && !switchCurrentProfile(fallback)) return false;
    if (globalMap_.value(QStringLiteral("profile.default")).toString() == safe
        && !save(QStringLiteral("profile.default"), fallback)) return false;
    // Drain writes before removal so an outgoing autosave cannot recreate this file.
    if (!flushPendingWrites()) return false;
    QFile file(profileFilePathForName(safe));
    if (!file.remove()) { reportError(QStringLiteral("Cannot delete %1: %2").arg(safe, file.errorString())); return false; }
    documents_.remove(safe);
    pending_.remove(safe);
    return true;
}

void DesktopSettingsStore::loadSettingsFromDisk()
{
    QVariantMap globalDocument;
    if (QFile::exists(settingsFilePath())) {
        QString error;
        if (!readDocument(settingsFilePath(), globalDocument, error)
            || !QJsonObject::fromVariantMap(globalDocument).value(QStringLiteral("settings")).isObject()) {
            readOnly_ = true;
            reportError(error.isEmpty() ? QStringLiteral("Invalid global configuration. The file has been preserved.") : error);
            return;
        }
    }
    const auto saved = globalDocument.value(QStringLiteral("settings")).toMap();
    const auto defaultName = canonicalProfileName(saved.value(QStringLiteral("profile.default"), QStringLiteral("default")).toString());
    currentProfile_ = canonicalProfileName(saved.value(QStringLiteral("profile.current"), defaultName).toString());
    globalMap_ = {{QStringLiteral("profile.default"), defaultName}, {QStringLiteral("profile.current"), currentProfile_}};
    if (!ensureProfile(currentProfile_)) return;
    profileMap_ = documents_.value(currentProfile_).value(QStringLiteral("settings")).toMap();
    if (!QFile::exists(settingsFilePath())) saveGlobal(globalMap_);
}
