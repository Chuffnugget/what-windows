#include "DesktopBackend.h"

#include "DesktopSettingsStore.h"
#include "app/ExportDestination.h"
#include "DesktopArchive.h"
#include "DesktopDocuments.h"
#include <QUuid>
#include <QThreadPool>
#include "DesktopLayoutYaml.h"
#include "DesktopLovelace.h"
#include <QFileDialog>
#include <QFutureWatcher>
#include <QPromise>
#include <QPointer>
#include <QJsonArray>
#include <QtConcurrent>
#include <QDebug>
#include <QDateTime>
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>

DesktopBackend::DesktopBackend(QObject* parent, const QString &dataDirectory, DesktopHomeAssistant *homeAssistant)
    : QObject(parent),
    homeAssistant_(homeAssistant ? homeAssistant : new DesktopHomeAssistant(this)),
    settings_(new DesktopSettingsStore(this, dataDirectory))
{
    qDebug() << "[DesktopBackend] init"
             << "profilesDir=" << settings_->profilesDirPath();

    connect(settings_, &DesktopSettingsStore::profileAboutToChange, this, &DesktopBackend::profileAboutToChange);
    connect(settings_, &DesktopSettingsStore::persistenceError, this, &DesktopBackend::persistenceError);
    connect(settings_, &DesktopSettingsStore::flushFinished, this, [this](bool saved) {
        if (!closePending_) return;
        closePending_ = false;
        emit closeFlushFinished(saved);
    });
    // Forward settings changes to QML
    connect(settings_, &DesktopSettingsStore::changed, this, &DesktopBackend::settingsChanged);

    connect(settings_, &DesktopSettingsStore::changed, this, [this](const QString &key, const QVariant &) {
        if (key == QStringLiteral("ui.accent")) emit accentColorChanged();
    });
}

QColor DesktopBackend::accentColor() const
{
    const auto name = settings_->load(QStringLiteral("ui.accent"), QStringLiteral("blue")).toString();
    if (name == QStringLiteral("purple")) return QColor("#c6b2e8");
    if (name == QStringLiteral("green")) return QColor("#94d4af");
    if (name == QStringLiteral("orange")) return QColor("#e6b572");
    if (name == QStringLiteral("red")) return QColor("#ff8585");
    static const QRegularExpression hex(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    if (hex.match(name).hasMatch()) return QColor(name);
    return QColor("#1eb9e8");
}

QVariantList DesktopBackend::widgetCatalogue() const { return DesktopArchive::widgetCatalogue(); }
int DesktopBackend::maximumWidgets() const { return DesktopArchive::maximumWidgets; }

bool DesktopBackend::acceptsDocument(const QUrl &url) const { return DesktopDocuments::supports(url); }

QVariantMap DesktopBackend::linkDocument(const QUrl &url) const { return DesktopDocuments::link(url); }

QVariantMap DesktopBackend::chooseDocument() const {
    const auto file = QFileDialog::getOpenFileName(nullptr, "Choose a document", {}, DesktopDocuments::filters());
    return file.isEmpty() ? QVariantMap{} : DesktopDocuments::link(QUrl::fromLocalFile(file));
}

QString DesktopBackend::requestDocument(const QString &reference, int page, const QFont &worksheetFont) {
    static QThreadPool readers;
    static const auto configured = [] { readers.setMaxThreadCount(2); return true; }();
    Q_UNUSED(configured);
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    watcher->setObjectName(id);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, watcher, &QObject::deleteLater);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, id] {
        if (!watcher->isCanceled()) emit documentReady(id, watcher->result());
    });
    // A fast pan or profile change can queue more work than is visible.
    // Allow the pool to skip stale jobs before opening a PDF or a mapped file.
    auto future = QtConcurrent::run(&readers, [reference, page, worksheetFont](QPromise<QVariantMap> &promise) {
        if (promise.isCanceled()) return;
        auto result = DesktopDocuments::read(reference, page, [&promise] { return promise.isCanceled(); });
        // Measuring every Excel cell on the GUI thread can stall the whole board.
        if (!promise.isCanceled() && result.value("mode") == "Worksheet")
            result.insert("grid", DesktopDocuments::worksheetGrid(result.value("text").toString(), worksheetFont));
        if (!promise.isCanceled()) promise.addResult(std::move(result));
    });
    connect(watcher, &QObject::destroyed, [future]() mutable {
        if (!future.isFinished()) future.cancel();
    });
    watcher->setFuture(future);
    return id;
}
void DesktopBackend::cancelDocument(const QString &request) {
    if (request.isEmpty()) return;
    if (auto *watcher = findChild<QFutureWatcherBase *>(request, Qt::FindDirectChildrenOnly)) {
        // Even a completed future may still have an undelivered signal.
        disconnect(watcher, nullptr, this, nullptr);
        watcher->cancel();
    }
}

QString DesktopBackend::widgetYaml(const QVariantMap &widget) const {
    return QString::fromUtf8(DesktopLayoutYaml::encode(DesktopLayoutYaml::widgetDocument(QJsonObject::fromVariantMap(widget))));
}

QVariantMap DesktopBackend::parseWidgetYaml(const QString &text) const {
    QString error;
    const auto document = DesktopLayoutYaml::parse(text.toUtf8(), error);
    QJsonObject widget;
    if (error.isEmpty()) widget = DesktopLayoutYaml::decodeWidget(document, error);
    return {{"error", error}, {"widget", widget.toVariantMap()}};
}

QString DesktopBackend::entityDataYaml(const QVariantMap &data) const {
    return QString::fromUtf8(DesktopLayoutYaml::encode(QJsonObject::fromVariantMap(data)));
}

namespace {
QVariantMap parseDashboard(const QString &text) {
    QString error;
    QStringList warnings;
    const auto document = DesktopLovelace::parse(text.toUtf8(), error, &warnings);
    QVariantMap parsed{{"error", error}, {"document", document.toVariantMap()}, {"warnings", warnings}};
    if (error.isEmpty() && (document.contains("decluttering_templates") || document.contains("streamline_templates")))
        parsed["expandedViews"] = DesktopLovelace::renderedViews(document).toVariantList();
    return parsed;
}
constexpr qsizetype inlineLimit = 8192;
}

QVariantMap DesktopBackend::parseLovelaceYaml(const QString &text) const {
    if (auto *hit = parsedYaml_.object(text)) return *hit;
    return parseDashboard(text);
}

QVariantMap DesktopBackend::requestLovelaceYaml(const QString &text) {
    if (auto *hit = parsedYaml_.object(text)) return *hit;
    if (text.size() <= inlineLimit) return parseDashboard(text);
    if (text.size() > 2 * 1024 * 1024) return {{"error", "Lovelace YAML exceeds 2 MiB."}};
    return {{"ticket", startLovelaceJob(text, {}, false)}};
}

QString DesktopBackend::encodeLovelaceAsync(const QJsonObject &document) {
    return startLovelaceJob({}, document, true);
}

QString DesktopBackend::startLovelaceJob(const QString &text, const QJsonObject &document, bool encode) {
    // Keep the worker independent of the lifetime of the profile and GUI.
    // A replaced request can drop both queued work and late delivery.
    static QThreadPool pool;
    static const auto configured = [] { pool.setMaxThreadCount(2); return true; }();
    Q_UNUSED(configured);
    const auto ticket = QStringLiteral("yaml-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto *job = new QFutureWatcher<QVariantMap>(this);
    job->setObjectName(ticket);
    connect(job, &QFutureWatcherBase::finished, job, &QObject::deleteLater);
    connect(job, &QFutureWatcherBase::finished, this, [this, job, text, ticket, encode] {
        if (job->isCanceled()) return;
        auto result = job->result();
        const auto yaml = encode ? result.take("yaml").toString() : text;
        if (!yaml.isEmpty())
            parsedYaml_.insert(yaml, new QVariantMap(result), qMax(qsizetype(65536), yaml.size()));
        if (encode) result.insert("yaml", yaml);
        emit lovelaceParsed(ticket, result);
    });
    job->setFuture(QtConcurrent::run(&pool, [text, document, encode](QPromise<QVariantMap> &promise) {
        if (promise.isCanceled()) return;
        const auto source = encode ? QString::fromUtf8(DesktopLovelace::encode(document)) : text;
        if (promise.isCanceled()) return;
        if (encode && source.isEmpty()) {
            QString error;
            DesktopLovelace::validate(document, error);
            if (error.isEmpty()) error = tr("This selection cannot be converted to dashboard YAML. Try fewer tabs.");
            promise.addResult(QVariantMap{{"error", error}});
            return;
        }
        auto parsed = parseDashboard(source);
        if (encode) parsed.insert("yaml", source);
        if (!promise.isCanceled()) promise.addResult(std::move(parsed));
    }));
    return ticket;
}

void DesktopBackend::cancelLovelaceYaml(const QString &ticket) {
    if (!ticket.startsWith("yaml-")) return;
    if (auto *job = findChild<QFutureWatcherBase *>(ticket, Qt::FindDirectChildrenOnly)) {
        disconnect(job, nullptr, this, nullptr);
        job->cancel();
    }
}

QJsonArray DesktopBackend::lovelaceViews(const QJsonObject &document) const {
    return DesktopLovelace::renderedViews(document);
}

QStringList DesktopBackend::lovelaceButtonReadings(const QJsonObject &fields) const {
    return DesktopLovelace::buttonReadings(fields);
}

QString DesktopBackend::lovelaceYaml(const QJsonObject &document) const {
    return QString::fromUtf8(DesktopLovelace::encode(document));
}

bool DesktopBackend::saveSetting(const QString& key, const QVariant& value)
{
    return settings_->save(key, value);
}

QVariant DesktopBackend::loadSetting(const QString& key, const QVariant& def) const
{
    const QVariant v = settings_->load(key, def);
    return v;
}

QVariantMap DesktopBackend::currentProfileSettings() const
{
    if (!settings_) return {};
    return settings_->activeProfileSettings();
}

bool DesktopBackend::configurationReadable() const { return settings_->configurationReadable(); }

QString DesktopBackend::profilesDir() const
{
    const QString dir = settings_->profilesDirPath();
    qDebug() << "[DesktopBackend] profilesDir ->" << dir;
    return dir;
}

QStringList DesktopBackend::listProfiles() const
{
    const QStringList p = settings_->listProfiles();
    qDebug() << "[DesktopBackend] listProfiles ->" << p;
    return p;
}

QString DesktopBackend::sanitizeProfileName(const QString &name) const
{
    return settings_->canonicalProfileName(name);
}

bool DesktopBackend::saveProfile(const QString& profileName, const QVariantMap& profileData)
{
    qDebug() << "[DesktopBackend] saveProfile" << profileName
             << "keys=" << profileData.keys();
    const bool ok = settings_->saveProfile(profileName, profileData);
    if (ok) emit profilesChanged();
    return ok;
}

QVariantMap DesktopBackend::loadProfile(const QString& profileName) const
{
    qDebug() << "[DesktopBackend] loadProfile" << profileName;
    return settings_->loadProfile(profileName);
}

bool DesktopBackend::deleteProfile(const QString& profileName)
{
    qDebug() << "[DesktopBackend] deleteProfile" << profileName;
    const bool ok = settings_->deleteProfile(profileName);
    if (ok) emit profilesChanged();
    return ok;
}

QUrl DesktopBackend::widgetSettingsFile() const { return QUrl::fromLocalFile(QDir(settings_->profilesDirPath()).absoluteFilePath("../widgets.ini")); }

QString DesktopBackend::lastError() const { return settings_->lastError(); }
int DesktopBackend::maximumProfileNameLength() const { return DesktopArchive::maximumProfileNameLength; }
bool DesktopBackend::flushPendingWrites() { return settings_->flushPendingWrites(); }
void DesktopBackend::requestCloseFlush() {
    closePending_ = true;
    settings_->requestFlush();
}

QFuture<bool> DesktopBackend::flushForExport() {
    // A simultaneous close and export share one drain. Destruction cancels
    // the future, so the caller can finish even if the canvas is disabled.
    auto saved = QtFuture::connect(settings_, &DesktopSettingsStore::flushFinished);
    settings_->requestFlush();
    return saved;
}
bool DesktopBackend::selectProfile(const QString &name) { return settings_->selectProfile(name); }
void DesktopBackend::rejectProfileChange() { settings_->rejectProfileChange(); }
bool DesktopBackend::queueProfileSave(const QString &name, const QVariantMap &document)
{ return settings_->queueProfileSave(name, document); }
bool DesktopBackend::acceptImportedProfile(QJsonObject profile, QString &error) {
    QString name = profile["profile"].toObject()["name"].toString();
    const auto names = listProfiles();
    const auto base = name;
    for (int suffix = 2; names.contains(name, Qt::CaseInsensitive); ++suffix) {
        const QString ending = " " + QString::number(suffix);
        name = base.left(DesktopArchive::maximumProfileNameLength - ending.size()).trimmed() + ending;
    }
    profile["profile"] = QJsonObject{{"name", name}, {"version", 1}};
    if (!DesktopArchive::valid({{"version", 1}, {"current", name}, {"default", name}, {"profiles", QJsonArray{profile}}})) {
        error = "Invalid Desktop profile name or layout.";
        return false;
    }
    if (!saveProfile(name, profile.toVariantMap())) { error = lastError(); return false; }
    emit profilesChanged();
    return true;
}

bool DesktopBackend::duplicateProfile(const QString &source, const QString &requested, bool rename) {
    if (transferBusy_) return false;
    emit profileSnapshotRequested();
    if (!flushPendingWrites()) return false;
    if (rename && source.compare("default", Qt::CaseInsensitive) == 0) {
        emit transferResult("The built-in default profile cannot be renamed. Duplicate it instead.", false);
        return false;
    }
    const auto name = sanitizeProfileName(requested);
    if (requested.trimmed().isEmpty() || !DesktopArchive::validProfileName(name) || listProfiles().contains(name, Qt::CaseInsensitive)) {
        emit transferResult("Choose a new profile name.", false); return false;
    }
    if (!DesktopArchive::validProfileName(source)) {
        emit transferResult("Invalid source profile name.", false);
        return false;
    }
    const auto directory = QDir(profilesDir()).absoluteFilePath("..");
    const auto sourcePath = settings_->profileFilePathForName(source);
    const auto statePath = widgetSettingsFile().toLocalFile();
    const auto sourceModified = QFileInfo(sourcePath).lastModified();
    const auto stateModified = QFileInfo(statePath).lastModified();
    const auto cachedSource = settings_->cachedProfile(source);
    using Result = QPair<QJsonObject, QString>;
    auto *watcher = new QFutureWatcher<Result>(this);
    transferBusy_ = true;
    emit transferBusyChanged();
    connect(watcher, &QFutureWatcher<Result>::finished, this, [=] {
        auto [profile, error] = watcher->result();
        if (rename && error.isEmpty()) {
            // An active board may have been edited while the worker was reading it.
            emit profileSnapshotRequested();
            if (!flushPendingWrites())
                error = lastError();
            else if (cachedSource != settings_->cachedProfile(source) ||
                     sourceModified != QFileInfo(sourcePath).lastModified() ||
                     stateModified != QFileInfo(statePath).lastModified())
                error = "The Desktop layout changed during rename. Try again.";
        }
        if (error.isEmpty()) error = applyProfileCopy(profile, source, name, rename);
        transferBusy_ = false;
        emit transferBusyChanged();
        emit transferResult(error.isEmpty() ? (rename ? "Profile renamed." : "Profile duplicated.") : error, error.isEmpty());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([directory, source] {
        QString error;
        const auto profile = DesktopArchive::captureProfile(directory, source, error);
        return Result{profile, error};
    }));
    return true;
}

QString DesktopBackend::applyProfileCopy(QJsonObject profile, const QString &source, const QString &name, bool rename) {
    if (listProfiles().contains(name, Qt::CaseInsensitive)) return "A profile with that name already exists.";
    QString error;
    profile["profile"] = QJsonObject{{"name", name}, {"version", 1}};
    if (!acceptImportedProfile(profile, error)) return error;
    if (rename) {
        if (loadSetting("profile.default").toString() == source && !saveSetting("profile.default", name)) return lastError();
        if (loadSetting("profile.current").toString() == source && !saveSetting("profile.current", name)) return lastError();
        if (!deleteProfile(source)) return "The copy was saved, but the original profile could not be removed.";
    }
    return {};
}

void DesktopBackend::exportProfile(const QString &name, QString path) {
    if (transferBusy_) return;
    const QPointer<DesktopBackend> guard(this);
    if (path.isEmpty()) path = QFileDialog::getSaveFileName(nullptr, "Export Desktop Profile", name + ".whatdesktop", "WHAT Desktop profile (*.whatdesktop)");
    if (!guard || path.isEmpty() || transferBusy_) return;
    transferBusy_ = true;
    emit transferBusyChanged();
    const auto directory = QDir(profilesDir()).absoluteFilePath("..");
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        transferBusy_ = false;
        emit transferBusyChanged();
        const auto error = watcher->isCanceled() ? QString("Desktop closed before export. Try again.") : watcher->result();
        emit transferResult(error.isEmpty() ? "Desktop profile exported." : error, error.isEmpty());
        watcher->deleteLater();
    });
    watcher->setFuture(flushForExport().then(QtFuture::Launch::Async, [directory, name, path](bool saved) {
        if (!saved) return QString("Could not save Desktop changes. Export cancelled.");
        if (ExportDestination::isWorkingFile(path, directory))
            return QString("WHAT uses that location for its settings. Choose another destination for the profile.");
        QString error;
        const auto profile = DesktopArchive::captureProfile(directory, name, error);
        return error.isEmpty() ? DesktopArchive::writeProfile(path, profile) : error;
    }));
}

void DesktopBackend::importProfile(QString path) {
    if (transferBusy_) return;
    const QPointer<DesktopBackend> guard(this);
    if (path.isEmpty()) path = QFileDialog::getOpenFileName(nullptr, "Import Desktop Profile", {}, "WHAT Desktop profile (*.whatdesktop)");
    if (!guard || path.isEmpty() || transferBusy_) return;
    transferBusy_ = true;
    emit transferBusyChanged();
    using Result = QPair<QJsonObject, QString>;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher] {
        auto result = watcher->result();
        if (result.second.isEmpty()) {
            importSources_ = DesktopArchive::importSources(result.first);
            if (!importSources_.isEmpty()) {
                pendingImport_ = std::move(result.first);
                emit importSourcesChanged();
                watcher->deleteLater();
                return;
            }
        }
        bool success = result.second.isEmpty() && acceptImportedProfile(result.first, result.second);
        transferBusy_ = false;
        emit transferBusyChanged();
        emit transferResult(success ? "Desktop profile imported. Select it to load." : result.second, success);
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([path] {
        QString error;
        const auto profile = DesktopArchive::readProfile(path, error);
        return Result{profile, error};
    }));
}

void DesktopBackend::finishProfileImport(const QVariantMap &destinations) {
    if (pendingImport_.isEmpty()) return;
    QString error;
    auto profile = DesktopArchive::remapImportedProfile(pendingImport_, destinations,
            homeAssistant() ? homeAssistant()->installations() : QVariantList{}, error);
    if (!error.isEmpty()) {
        emit transferResult(error, false);
        return;
    }
    const bool success = acceptImportedProfile(profile, error);
    cancelProfileImport();
    emit transferResult(success ? "Desktop profile imported. Select it to load." : error, success);
}

void DesktopBackend::cancelProfileImport() {
    if (pendingImport_.isEmpty()) return;
    pendingImport_ = {};
    importSources_.clear();
    transferBusy_ = false;
    emit importSourcesChanged();
    emit transferBusyChanged();
}
