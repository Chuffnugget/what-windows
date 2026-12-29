#include "DesktopHomeAssistant.h"
#include "DesktopCameraConsumers.h"
#include "DesktopLayoutYaml.h"
#include "app/InstallationConfig.h"
#include "app/SensorPresentation.h"
#include "comms/NetworkServiceDashboard.h"

#include <QDesktopServices>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>
#include <utility>
#include <QUuid>
#include <QtCore/qtsymbolmacros.h>

// WHAT.Desktop is a static QML module without a plugin. Keep its generated
// type registration linked in every app and test that owns the bridge.
QT_DECLARE_EXTERN_SYMBOL_VOID(qml_register_types_WHAT_Desktop)

namespace {
constexpr int maximumWatches = 128;
constexpr int maximumQueuedDetails = 512; // One full board per installation.
constexpr int maximumActiveDetails = 4;   // Leave HA capacity for subscriptions and interactive commands.
constexpr int detailSpacingMs = 50;
constexpr int detailWindowMs = maximumActiveDetails * detailSpacingMs;
QString newId() { return QUuid::createUuid().toString(QUuid::Id128); }

struct Page { const char *key; const char *name; const char *path; };
constexpr Page navigation[] = {
    {"dashboard", "Dashboard", "/"}, {"entities", "Entities", "/config/entities"},
    {"devices", "Devices", "/config/devices/dashboard"}, {"integrations", "Integrations", "/config/integrations/dashboard"},
    {"helpers", "Helpers", "/config/helpers"}, {"automations", "Automations", "/config/automation/dashboard"},
    {"scripts", "Scripts", "/config/script/dashboard"}, {"scenes", "Scenes", "/config/scene/dashboard"},
    {"blueprints", "Blueprints", "/config/blueprint/dashboard"}, {"system", "System", "/config/system"},
    {"settings", "Settings", "/config/dashboard"},
    {"what-integration", "WHAT integration", "/config/integrations/integration/what"}
};

QVariantMap reference(const QVariantMap &binding) {
    if (binding.contains("template")) {
        const auto source = binding.value("template").toString();
        if (source.isEmpty() || source.size() > 1024) return {};
        return {{"template", source}};
    }
    QVariantMap ref;
    for (const auto *field : {"entity_id", "registry_id"}) {
        const auto value = binding.value(field).toString();
        if (!value.isEmpty() && value.size() <= 255)
            ref.insert(field, value);
    }
    return ref;
}

QString interrupted(const QString &op) {
    return op == "action"
        ? QStringLiteral("The connection changed before Home Assistant confirmed the action. Check the target before retrying.")
        : QStringLiteral("The Home Assistant connection changed.");
}

QVariantMap cameraReference(const QVariantMap &binding) {
    const auto ref = reference(binding);
    static const QRegularExpression camera(QStringLiteral("^camera\\.[a-z0-9_]+\\z"));
    if (!camera.match(ref.value("entity_id").toString()).hasMatch() ||
        (!binding.value("registry_id").toString().isEmpty() && !ref.contains("registry_id")))
        return {};
    return ref;
}
}

DesktopHomeAssistant::DesktopHomeAssistant(QObject *parent) : QObject(parent) {
    QT_KEEP_SYMBOL(qml_register_types_WHAT_Desktop)
    flushTimer_.setSingleShot(true);
    connect(&flushTimer_, &QTimer::timeout, this, &DesktopHomeAssistant::flushSubscriptions);
    detailTimer_.setSingleShot(true);
    connect(&detailTimer_, &QTimer::timeout, this, &DesktopHomeAssistant::flushDetails);
    // Successful reads, route changes, timeouts and deferred failures all
    // finish through result(). Busy retries keep the original request ID.
    connect(this, &DesktopHomeAssistant::result, this,
            [this](const QString &id, bool ok, const QVariantMap &payload) {
        if (auto reply = detailReplies_.take(id))
            emit reply->finished(id, ok, payload);
    });
    deadlineTimer_.setInterval(500);
    connect(&deadlineTimer_, &QTimer::timeout, this, [this] {
        const auto ids = pending_.keys();
        for (const auto &id : ids) {
            const auto it = pending_.constFind(id);
            if (it == pending_.cend() || !it->deadline.hasExpired())
                continue;
            const auto job = pending_.take(id);
            const QString reason = job.op == "action"
                ? QStringLiteral("Home Assistant did not confirm the action in time. Check the target before retrying.")
                : QStringLiteral("Home Assistant did not reply in time.");
            if (job.op == "subscribe")
                retrySubscription(job.installation, id);
            if (job.op == "camera_open" || DesktopDashboardRead::isRequest(job.op))
                emit request(job.installation, job.route, {{"type", "desktop_request"}, {"op", "cancel"},
                                                            {"id", newId()}, {"target", id}});
            const auto home = houses_.constFind(job.installation);
            if (home != houses_.cend() && !home->detailQueue.isEmpty()) scheduleDetails();
            emit result(id, false, {{"message", reason}, {"code", "timeout"}});
            if (job.op == "camera_open") emit cameraSlotReleased(job.installation);
        }
        const auto homes = snapshotDeadlines_.keys();
        for (const auto &installation : homes) {
            const auto deadline = snapshotDeadlines_.constFind(installation);
            if (deadline == snapshotDeadlines_.cend() || !deadline->hasExpired()) continue;
            snapshotDeadlines_.remove(installation);
            auto house = houses_.find(installation);
            if (house == houses_.end() || house->snapshotMissing.isEmpty()) continue;
            // No completion packet arrived. Retire this subscription before
            // notifying widgets, so a late packet cannot restore an old grant.
            house->subscription.clear();
            if (house->requestedSubscription.isEmpty()) scheduleSubscription(installation);
            acceptRows(installation, {{"snapshot_complete",true},
                {"message",tr("Incomplete update. Requesting fresh readings…")}});
        }
        updateDeadlineTimer();
    });
}

void DesktopHomeAssistant::updateDeadlineTimer() {
    if (pending_.isEmpty() && snapshotDeadlines_.isEmpty()) deadlineTimer_.stop();
    else if (!deadlineTimer_.isActive()) deadlineTimer_.start();
}

QVariantList DesktopHomeAssistant::pages() const {
    QVariantList rows;
    for (const auto &page : navigation)
        rows.append(QVariantMap{{"id", QString::fromLatin1(page.key)}, {"name", QString::fromLatin1(page.name)}});
    return rows;
}

bool DesktopHomeAssistant::openPage(const QString &installation, const QString &pageKey) const {
    const auto it = houses_.constFind(installation);
    if (it == houses_.cend() || it->route.isEmpty() || it->webBase.isEmpty()) return false;
    for (const auto &page : navigation) {
        if (pageKey == QLatin1String(page.key)) {
            auto url = it->webBase;
            url.setPath(QString::fromLatin1(page.path));
            return QDesktopServices::openUrl(url);
        }
    }
    return false;
}

QVariantList DesktopHomeAssistant::installations() const {
    QVariantList rows;
    for (const auto &id : order_) {
        const auto it = houses_.constFind(id);
        if (it != houses_.cend())
            rows.append(QVariantMap{{"id", id}, {"name", it->name}, {"enabled", it->enabled},
                                    {"connected", it->connected}, {"supported", !it->route.isEmpty()},
                                    {"dashboardImport", it->dashboardImport},
                                    {"templates", it->templates}, {"webAvailable", !it->webBase.isEmpty()}, {"lastSeenMs", it->lastSeen}});
    }
    InstallationConfig::labelHomes(rows);
    return rows;
}

void DesktopHomeAssistant::setInstallations(const QVariantList &entries, const QString &preferredId) {
    const auto before = installations();
    QStringList order;
    for (const auto &entry : entries) {
        const auto row = entry.toMap();
        const auto id = row.value("id").toString();
        if (id.isEmpty() || order.contains(id)) continue;
        order.append(id);
        auto &house = houses_[id];
        house.name = row.value("name").toString();
        house.enabled = row.value("enabled").toBool();
        house.connected = house.enabled && row.value("connected").toBool();
        house.lastSeen = row.value("state").toMap().value("lastCommunication", house.lastSeen).toLongLong();
        if (!house.enabled) {
            // Disconnecting still permits verified offline PC readings. Disabling
            // the installation must also invalidate those associations on disk.
            if (origins_.remove(id)) {
                if (settings_) settings_->setValue("desktop/local_origins", origins_);
                emit localOriginsChanged();
            }
            if (!house.route.isEmpty()) {
                setRoute(id, {});
            } else {
                const auto keys = house.readings.keys();
                for (auto &reading : house.readings) {
                    reading.origin.clear();
                    reading.sample.clear();
                }
                for (const auto &key : keys) notifyReading(id, key);
            }
        }
    }
    for (const auto &id : std::as_const(order_)) {
        if (order.contains(id)) continue;
        setRoute(id, {});
        retire(id);
        for (const auto &reading : std::as_const(houses_[id].readings)) reading.updates->deleteLater();
        houses_.remove(id);
        dirty_.remove(id);
        watches_.removeIf([this, &id](auto it) {
            if (it.value().first != id) return false;
            attributeHandles_.remove(it.key());
            return true;
        });
        if (origins_.remove(id) && settings_) settings_->setValue("desktop/local_origins", origins_);
    }
    order_ = order;
    const auto defaultId = order.contains(preferredId) ? preferredId : order.value(0);
    const bool defaultChanged = defaultInstallation_ != defaultId;
    defaultInstallation_ = defaultId;
    if (before != installations()) emit installationsChanged();
    if (defaultChanged) emit defaultInstallationIdChanged();
}

void DesktopHomeAssistant::setConnection(const QString &installation, const QVariantMap &status) {
    auto it = houses_.find(installation);
    if (it == houses_.end()) return;
    const bool connected = it->enabled && status.value("clients").toInt() > 0;
    const bool changed = connected != it->connected;
    it->connected = connected;
    it->lastSeen = status.value("lastCommunication", it->lastSeen).toLongLong();
    // Heartbeats update the underlying timestamp. Refresh selectors only on a
    // connection transition, avoiding periodic rebuilds of every property editor.
    if (changed) {
        const auto keys = it->readings.keys();
        const bool noRoute = it->route.isEmpty();
        emit installationsChanged();
        if (noRoute) {
            for (const auto &key : keys) notifyReading(installation, key);
            emit readingsChanged(installation);
        }
    }
}

void DesktopHomeAssistant::setRoute(const QString &installation, const QString &route) {
    auto it = houses_.find(installation);
    if (it == houses_.end() || it->route == route || (!it->enabled && !route.isEmpty())) return;
    retire(installation);
    it->route = route;
    it->templates = false;
    it->cameraStream = false;
    it->dashboardImport = false;
    it->webBase = QUrl{};
    it->subscription.clear();
    it->requestedSubscription.clear();
    it->requestedKeys.clear();
    it->snapshotMissing.clear();
    it->retryDelayMs = 250;
    const auto keys = it->readings.keys();
    for (auto &reading : it->readings) {
        reading.row.clear();
        if (!route.isEmpty() || !it->enabled) {
            reading.origin.clear();
            reading.sample.clear();
        }
    }
    if (!route.isEmpty()) {
        it->connected = true;
        if (!keys.isEmpty()) scheduleSubscription(installation);
    }
    emit installationsChanged();
    for (const auto &key : keys) notifyReading(installation, key);
    emit readingsChanged(installation);
}

void DesktopHomeAssistant::notifyReading(const QString &installation, const QString &key) {
    const auto house = houses_.constFind(installation);
    if (house == houses_.cend()) return;
    const auto reading = house->readings.constFind(key);
    if (reading != house->readings.cend()) emit reading->updates->changed();
}

void DesktopHomeAssistant::failLater(const QString &id, const QString &reason, const QString &code) {
    QVariantMap payload{{"message", reason}};
    if (!code.isEmpty()) payload.insert("code", code);
    QTimer::singleShot(0, this, [this, id, payload] { emit result(id, false, payload); });
}

void DesktopHomeAssistant::retire(const QString &installation) {
    snapshotDeadlines_.remove(installation);
    auto home = houses_.find(installation);
    if (home != houses_.end()) {
        for (const auto &read : std::as_const(home->detailQueue))
            failLater(read.message["id"].toString(), interrupted("detail"));
        home->detailQueue.clear();
        home->detailWindow.clear();
        home->preferCameraPreview = false;
        home->nextDetail = QDeadlineTimer{};
    }
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (it->installation != installation) { ++it; continue; }
        failLater(it.key(), interrupted(it->op));
        it = pending_.erase(it);
    }
    updateDeadlineTimer();
}

QString DesktopHomeAssistant::bindingKey(const QVariantMap &binding) const {
    const auto ref = reference(binding);
    if (ref.contains("template"))
        return "template:" + QString::fromLatin1(QCryptographicHash::hash(ref["template"].toString().toUtf8(), QCryptographicHash::Sha256).toHex());
    return ref.value("registry_id", ref.value("entity_id")).toString();
}

QVariantMap DesktopHomeAssistant::watch(const QString &installation, const QVariantMap &binding) {
    const auto key = bindingKey(binding);
    auto house = houses_.find(installation);
    if (house == houses_.end() || key.isEmpty()) return {};
    if (binding.contains("template") && !house->templates) return {};
    if (!house->readings.contains(key)) {
        const auto ref = reference(binding);
        const auto bytes = QJsonDocument(QJsonObject::fromVariantMap(ref)).toJson(QJsonDocument::Compact).size() + 1;
        if (house->readings.size() >= maximumWatches || house->bindingBytes + bytes > 60000) {
            // A paged filter can give up part of its page for a visible control.
            // The priority hint stays on this PC, outside the wire reference.
            if (!binding.value("filter_watch").toBool())
                emit watchCapacityNeeded(installation);
            return {{"atCapacity", true}};
        }
        auto &reading = house->readings[key];
        reading.updates = new DesktopReadingUpdates(this);
        reading.binding = ref;
        if (house->route.isEmpty() && house->enabled && ref.contains("registry_id")) {
            const auto cached = origins_.value(installation).toMap().value(key).toMap();
            if (!pc_.isEmpty() && cached.value("local_pc").toString() == pc_) reading.origin = cached;
        }
        reading.bindingBytes = bytes;
        house->bindingBytes += bytes;
        scheduleSubscription(installation, true);
    }
    ++house->readings[key].references;
    const auto handle = newId();
    if (binding.value("remote_attributes").toBool()) {
        attributeHandles_.insert(handle);
        if (++house->readings[key].attributeReferences == 1 && !house->readings[key].sample.isEmpty())
            scheduleSubscription(installation);
    }
    watches_.insert(handle, {installation, key});
    return {{"handle", handle}, {"updates", QVariant::fromValue(static_cast<QObject *>(house->readings[key].updates))}};
}

void DesktopHomeAssistant::unwatch(const QString &handle) {
    const auto where = watches_.take(handle);
    const bool attributes = attributeHandles_.remove(handle);
    auto house = houses_.find(where.first);
    if (house == houses_.end()) return;
    auto it = house->readings.find(where.second);
    if (it != house->readings.end() && attributes && --it->attributeReferences == 0 && !it->sample.isEmpty())
        scheduleSubscription(where.first);
    if (it != house->readings.end() && --it->references == 0) {
        const bool camera = it->row.value("domain") == "camera";
        house->bindingBytes -= it->bindingBytes;
        it->updates->deleteLater();
        house->readings.erase(it);
        scheduleSubscription(where.first, true);
        if (camera) revokeCameraConsumers(where.first, where.second);
        emit watchCapacityAvailable(where.first);
    }
}

QVariantMap DesktopHomeAssistant::state(const QString &installation, const QVariantMap &binding) const {
    const auto house = houses_.constFind(installation);
    if (house == houses_.cend()) return {};
    const auto it = house->readings.constFind(bindingKey(binding));
    if (it == house->readings.cend()) return {};
    return currentRow(*house, *it, binding.value(QStringLiteral("remote_attributes")).toBool());
}

QVariantMap DesktopHomeAssistant::currentRow(const House &house, const Watched &reading, bool remoteAttributes) {
    if (house.enabled && (!house.route.isEmpty() || !house.connected)
            && !reading.sample.isEmpty() && !remoteAttributes) {
        auto data = reading.row.isEmpty() ? reading.origin : reading.row;
        data.insert("state", reading.sample["state"]);
        data.insert("unit", reading.sample["unit"]);
        data.insert("available", true);
        data.insert("local", true);
        data.remove(QStringLiteral("state_present"));
        return data;
    }
    if (!reading.row.isEmpty() || !house.route.isEmpty()) return reading.row;
    return {{"available", false}, {"state", "unavailable"}};
}

// Only scalar states cross into QML for a plain state filter. Resolve each
// handle afresh so removed watches cannot read a replacement or another home.
QVariantList DesktopHomeAssistant::filterStates(const QString &installation, const QStringList &handles) const {
    const auto house = houses_.constFind(installation);
    if (house == houses_.cend() || !house->enabled || handles.size() > maximumWatches) return {};
    const bool online = house->connected && !house->route.isEmpty();
    QVariantList states;
    states.reserve(handles.size());
    for (const auto &handle : handles) {
        states.append(QVariant{});
        const auto watch = watches_.constFind(handle);
        if (watch == watches_.cend() || watch->first != installation) continue;
        const auto reading = house->readings.constFind(watch->second);
        if (reading == house->readings.cend()) continue;
        const auto row = currentRow(*house, *reading, attributeHandles_.contains(handle));
        if ((!online && !row.value(QStringLiteral("local")).toBool())
                || !row.value(QStringLiteral("state_present"), true).toBool()
                || row.value(QStringLiteral("entity_id")).toString().isEmpty()) continue;
        const auto value = row.value(QStringLiteral("state"));
        if (value.typeId() == QMetaType::QString || value.typeId() == QMetaType::Bool
                || value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Float
                || value.typeId() == QMetaType::LongLong || value.typeId() == QMetaType::ULongLong
                || value.typeId() == QMetaType::Int || value.typeId() == QMetaType::UInt)
            states.last() = value;
    }
    return states;
}

void DesktopHomeAssistant::setDashboardMotion(QObject *board, const QString &installation) {
    if (!board) return;
    for (auto it = houses_.begin(); it != houses_.end(); ++it) {
        if (!installation.isEmpty() && it.key() == installation) {
            it->movingBoard = board;
        } else if (it->movingBoard == board) {
            it->movingBoard.clear();
            if (dirty_.contains(it.key()) && !it->watchDeadline.hasExpired()) {
                it->watchDeadline = {};
                armSubscriptionTimer(0);
            }
        }
    }
}

void DesktopHomeAssistant::armSubscriptionTimer(int delayMs) {
    if (!flushTimer_.isActive() || flushTimer_.remainingTime() > delayMs)
        flushTimer_.start(delayMs);
}

void DesktopHomeAssistant::scheduleSubscription(const QString &installation, bool watchChange) {
    auto it = houses_.find(installation);
    if (it == houses_.end()) return;
    // During a pan the visible set can change on every frame. Coalesce
    // replacement snapshots for this home only, starting a fixed deadline
    // on the first change. Existing values and revocations still flow live.
    if (!watchChange || !it->movingBoard || it->subscription.isEmpty() || it->readings.isEmpty())
        it->watchDeadline = {};
    else if (!dirty_.contains(installation))
        it->watchDeadline.setRemainingTime(135);
    dirty_.insert(installation);
    armSubscriptionTimer(it->watchDeadline.hasExpired() ? 40 : int(it->watchDeadline.remainingTime()));
}

void DesktopHomeAssistant::setLocalSource(const QString &pc, QSettings *settings) {
    pc_ = pc;
    settings_ = settings;
    if (settings_) origins_ = settings_->value("desktop/local_origins").toMap();
}

void DesktopHomeAssistant::rememberOrigin(const QString &installation, const QString &key, const QVariantMap &origin) {
    auto entries = origins_.value(installation).toMap();
    if (entries.value(key).toMap() == origin) return;
    if (origin.isEmpty()) {
        entries.remove(key);
    } else {
        if (!entries.contains(key) && entries.size() >= 512) entries.erase(entries.begin());
        entries.insert(key, origin);
    }
    if (entries.isEmpty()) origins_.remove(installation);
    else origins_.insert(installation, entries);
    if (settings_) settings_->setValue("desktop/local_origins", origins_);
    emit localOriginsChanged();
}

QSet<QString> DesktopHomeAssistant::localReadingIds() const {
    QSet<QString> ids;
    for (const auto &house : houses_) {
        if (!house.enabled || (house.connected && house.route.isEmpty())) continue;
        for (const auto &watch : house.readings) {
            if (!watch.origin.isEmpty() && watch.references > watch.attributeReferences)
                ids.insert(watch.origin.value("local_reading_id").toString());
        }
    }
    return ids;
}

void DesktopHomeAssistant::updateLocalReadings(const QSet<QString> &sampled, const QVariantList &rows) {
    QHash<QString, QVariantMap> samples;
    for (const auto &value : rows) {
        const auto row = value.toMap();
        const auto id = row.value("id").toString();
        if (!sampled.contains(id) || !row.value("available").toBool() || row.value("value").isNull()) continue;
        const auto raw = row.value("value");
        const auto state = row.value("kind") == "binary" ? (raw.toBool() ? QStringLiteral("on") : QStringLiteral("off"))
                                                          : raw.toString();
        samples.insert(id, {{"state", state}, {"unit", SensorPresentation::unit(row)}});
    }
    QList<QPair<QString, QString>> changed;
    for (auto house = houses_.begin(); house != houses_.end(); ++house) {
        if (!house->enabled) continue;
        for (auto watch = house->readings.begin(); watch != house->readings.end(); ++watch) {
            const auto id = watch->origin.value("local_reading_id").toString();
            if (!sampled.contains(id)) continue;
            const auto sample = samples.value(id);
            if (sample == watch->sample) continue;
            if (watch->sample.isEmpty() != sample.isEmpty() && !house->route.isEmpty() && !watch->attributeReferences) {
                scheduleSubscription(house.key());
                // The previous HA state was captured before we stopped subscribing to its values.
                if (sample.isEmpty()) {
                    watch->row["available"] = false;
                    watch->row["state"] = "unavailable";
                    watch->row["state_present"] = false;
                }
            }
            watch->sample = sample;
            changed.append({house.key(), watch.key()});
        }
    }
    QSet<QString> refreshed;
    for (const auto &[home, key] : changed) {
        notifyReading(home, key);
        refreshed.insert(home);
    }
    for (const auto &home : refreshed) emit readingsChanged(home);
}

void DesktopHomeAssistant::flushSubscriptions() {
    const auto dirty = std::exchange(dirty_, {});
    for (const auto &id : dirty) {
        auto it = houses_.find(id);
        if (it == houses_.end() || it->route.isEmpty() ||
            (it->readings.isEmpty() && it->subscription.isEmpty() && it->requestedSubscription.isEmpty())) continue;
        if (it->movingBoard && !it->watchDeadline.hasExpired()) {
            dirty_.insert(id);
            armSubscriptionTimer(int(it->watchDeadline.remainingTime()));
            continue;
        }
        it->watchDeadline = {};
        QJsonArray bindings;
        it->requestedKeys.clear();
        for (auto watch = it->readings.cbegin(); watch != it->readings.cend(); ++watch) {
            const auto &reading = watch.value();
            if (it->templates || !reading.binding.contains("template")) {
                auto ref = QJsonObject::fromVariantMap(reading.binding);
                if (!reading.sample.isEmpty() && !reading.attributeReferences) ref.insert("prefer_local", true);
                bindings.append(ref);
                it->requestedKeys.insert(watch.key());
            }
        }
        send(id, "subscribe", {{"bindings", bindings}});
    }
}

void DesktopHomeAssistant::retrySubscription(const QString &installation, const QString &id) {
    auto house = houses_.find(installation);
    if (house == houses_.end() || house->requestedSubscription != id) return;
    const int delay = house->retryDelayMs;
    house->retryDelayMs = qMin(delay * 2, 30000);
    QTimer::singleShot(delay, this, [this, installation, id] {
        auto house = houses_.constFind(installation);
        if (house != houses_.cend() && house->requestedSubscription == id && !house->route.isEmpty())
            scheduleSubscription(installation);
    });
}

QString DesktopHomeAssistant::listDashboards(const QString &installation) {
    return send(installation, "dashboard_list", {});
}

QString DesktopHomeAssistant::fetchDashboard(const QString &installation, const QString &urlPath) {
    return send(installation, "dashboard_get", {{"url_path", urlPath}});
}

QString DesktopHomeAssistant::send(const QString &installation, const QString &op, QJsonObject parameters,
                                  QSharedPointer<DesktopCameraConsumers> consumers) {
    const auto id = newId();
    auto house = houses_.find(installation);
    if (house == houses_.end() || !house->enabled || house->route.isEmpty()) {
        const bool connected = house != houses_.end() && house->enabled && house->connected;
        failLater(id, connected ? "Enable WHAT Desktop access in this installation's integration options and check its version."
                                : "This Home Assistant installation is offline or disabled.");
        return id;
    }
    const bool dashboard = DesktopDashboardRead::isRequest(op);
    if (dashboard && (!house->connected || !house->dashboardImport)) {
        failLater(id, house->connected
            ? "Enable View all entities and Allow dashboard imports in the WHAT integration for this PC."
            : "This Home Assistant installation is offline.", "dashboard_unavailable");
        return id;
    }
    if (op == "dashboard_get" && !DesktopDashboardRead::validPath(parameters["url_path"])) {
        failLater(id, "Invalid dashboard path.", "invalid_dashboard");
        return id;
    }
    parameters.insert("id", id);
    parameters.insert("op", op);
    parameters.insert("type", "desktop_request");
    // A name-only binding must still refer to the row seen at the click,
    // even if delivery or a queued detail read is delayed.
    if (op == "action" || op == "detail" || op == "camera_open") {
        const auto binding = parameters.value("binding").toObject();
        const auto entity = binding.value("entity_id").toString();
        if (!entity.isEmpty() && !binding.contains("registry_id")) {
            const auto it = house->readings.constFind(entity);
            if (it != house->readings.cend() && it->row.value("entity_id").toString() == entity &&
                it->row.contains("registry_id"))
                parameters.insert("expected_registry_id", it->row.value("registry_id").toString());
        }
    }
    if (op == "detail") {
        if (house->detailQueue.size() >= maximumQueuedDetails)
            failLater(id, "Too many detail reads are waiting for this installation.", "busy");
        else {
            house->detailQueue.append({parameters, 0});
            scheduleDetails();
        }
        return id;
    }
    qsizetype count = 0;
    for (const auto &job : std::as_const(pending_)) {
        if (job.installation != installation) continue;
        if (dashboard && DesktopDashboardRead::isRequest(job.op)) {
            failLater(id, "A dashboard request is already in progress.", "busy");
            return id;
        }
        ++count;
    }
    if (count >= 60 && op != "subscribe") {
        failLater(id, "Too many requests are waiting for this installation.", "busy");
        return id;
    }
    if (op == "subscribe") {
        pending_.remove(house->requestedSubscription);
        house->requestedSubscription = id;
    }
    // Opening a camera can include a six-second reader handoff and a
    // twelve-second first frame. The shorter frame watchdog starts on delivery.
    pending_.insert(id, {installation, house->route, op, QDeadlineTimer(20000), {}, {}, std::move(consumers)});
    updateDeadlineTimer();
    emit request(installation, house->route, parameters);
    return id;
}

void DesktopHomeAssistant::scheduleDetails(int delayMs) {
    if (!detailTimer_.isActive() || detailTimer_.remainingTime() > delayMs)
        detailTimer_.start(delayMs);
}

void DesktopHomeAssistant::flushDetails() {
    const auto installations = order_;
    for (const auto &id : installations) {
        auto home = houses_.find(id);
        if (home == houses_.end() || home->detailQueue.isEmpty()) continue;
        int active = 0;
        for (const auto &job : std::as_const(pending_))
            if (job.installation == id && job.op != "camera_open") ++active;
        if (active >= maximumActiveDetails) continue;
        // An idle connection can start a chart's series together. Charge
        // every read (including retries and cancelled reads) to the same
        // sliding window: four starts per 200 ms, still 20 per second.
        while (!home->detailWindow.isEmpty() && home->detailWindow.constFirst().hasExpired())
            home->detailWindow.removeFirst();
        int delay = int(home->nextDetail.remainingTime());
        if (home->detailWindow.size() >= maximumActiveDetails)
            delay = qMax(delay, qMax(1, int(home->detailWindow.constFirst().remainingTime())));
        if (delay > 0) {
            scheduleDetails(delay);
            continue;
        }
        // A wall of refreshing camera previews can keep this queue full.
        // Alternate when both types are waiting, preserving FIFO within each.
        const auto &queue = std::as_const(home->detailQueue);
        const auto preferred = std::find_if(queue.cbegin(), queue.cend(),
            [camera = home->preferCameraPreview](const DetailRead &read) { return read.cameraPreview() == camera; });
        const auto read = home->detailQueue.takeAt(preferred == queue.cend() ? 0 : preferred - queue.cbegin());
        home->preferCameraPreview = !read.cameraPreview();
        const auto route = home->route;
        const auto requestId = read.message["id"].toString();
        pending_.insert(requestId, {id, route, "detail", QDeadlineTimer(20000), read});
        home->detailWindow.append(QDeadlineTimer(detailWindowMs, Qt::PreciseTimer));
        const int spacing = read.message["kind"] == "history" ? 0 : detailSpacingMs;
        home->nextDetail = QDeadlineTimer(spacing);
        if (!home->detailQueue.isEmpty()) scheduleDetails(spacing);
        updateDeadlineTimer();
        emit request(id, route, read.message);
    }
}

QString DesktopHomeAssistant::search(const QString &installation, const QString &query, const QString &kind,
                                     int offset, const QString &area, const QString &domain) {
    QJsonObject filters{{"query", query.left(128)}, {"kind", kind}, {"offset", qMax(0, offset)},
                        {"limit", 25}, {"continuous", true}};
    if (!area.isEmpty())
        filters.insert("area", area.left(256));
    if (!domain.isEmpty())
        filters.insert("domain", domain.left(128));
    return send(installation, "search", filters);
}

QString DesktopHomeAssistant::searchDevice(const QString &installation, const QString &deviceId, int offset) {
    static const QRegularExpression format(QStringLiteral("^[a-f0-9]{32}$"));
    if (deviceId.size() != 32 || !format.match(deviceId).hasMatch()) {
        const auto id = newId();
        failLater(id, tr("Invalid Home Assistant device ID."));
        return id;
    }
    return send(installation, "search", {{"device_id", deviceId}, {"offset", qMax(0, offset)}, {"limit", 25}});
}

QString DesktopHomeAssistant::act(const QString &installation, const QVariantMap &binding,
                                  const QString &action, const QVariantMap &data) {
    return send(installation, "action", {{"binding", QJsonObject::fromVariantMap(reference(binding))},
                                         {"action", action}, {"data", QJsonObject::fromVariantMap(data)}});
}

QString DesktopHomeAssistant::detail(const QString &installation, const QVariantMap &binding,
                                     const QString &kind, const QVariantMap &options) {
    auto parameters = QJsonObject::fromVariantMap(options);
    parameters.insert("binding", QJsonObject::fromVariantMap(reference(binding)));
    parameters.insert("kind", kind);
    return send(installation, "detail", parameters);
}

QString DesktopHomeAssistant::detailFor(DesktopDetailReply *reply, const QString &installation,
                                        const QVariantMap &binding, const QString &kind,
                                        const QVariantMap &options) {
    if (!reply) return {};
    // detail() queues the request or posts a deferred failure. Neither
    // path can synchronously deliver a reply before registration.
    const auto id = detail(installation, binding, kind, options);
    detailReplies_.insert(id, reply);
    return id;
}

bool DesktopHomeAssistant::cameraStreaming(const QString &installation) const {
    const auto home = houses_.constFind(installation);
    return home != houses_.cend() && home->enabled && !home->route.isEmpty() && home->cameraStream;
}

bool DesktopHomeAssistant::cameraSlotAvailable(const QString &installation) const {
    if (!cameraStreaming(installation)) return false;
    int active = 0;
    for (const auto &job : pending_)
        if (job.installation == installation && job.op == "camera_open" && ++active >= DesktopCameraFlow::maxStreams)
            return false;
    return true;
}

QString DesktopHomeAssistant::openCamera(const QString &installation, const QVariantMap &binding, int fps) {
    if (!cameraSlotAvailable(installation) || !DesktopCameraFlow::validRate(fps)) return {};
    const auto ref = cameraReference(binding);
    if (ref.isEmpty()) return {};
    return send(installation, "camera_open", {{"binding", QJsonObject::fromVariantMap(ref)}, {"fps", fps}});
}

QVariantMap DesktopHomeAssistant::acquireCamera(const QString &installation, const QVariantMap &binding, int fps) {
    if (!cameraStreaming(installation) || !DesktopCameraFlow::validRate(fps)) return {};
    const auto ref = cameraReference(binding);
    if (ref.isEmpty()) return {};
    const auto row = state(installation, ref);
    const auto entity = ref.value("entity_id").toString();
    const auto registry = row.value("registry_id").toString();
    const auto key = bindingKey(ref);
    // Match the watched live row, never just a saved name. Keep name-pinned
    // and registry-bound reads separate because HA's rename policy differs.
    const bool verified = !registry.isEmpty() && registry.size() <= 255 && row.value("available").toBool()
        && row.value("domain") == "camera" && row.value("entity_id") == entity
        && (!ref.contains("registry_id") || ref.value("registry_id") == registry);
    const auto route = houses_.constFind(installation)->route;
    if (verified) {
        for (auto it = pending_.cbegin(); it != pending_.cend(); ++it) {
            const auto &group = it->consumers;
            if (!group || it->installation != installation || it->route != route || it->deadline.hasExpired()
                || group->watchKey != key || group->entity != entity || group->registry != registry || group->fps != fps)
                continue;
            const auto token = newId();
            const int after = it->camera.latestSequence();
            group->joinedAfter.insert(token, after);
            return {{"id", it.key()}, {"consumer", token}, {"after", after}};
        }
    }
    if (!cameraSlotAvailable(installation)) return {{"waiting", true}};
    if (!verified) return {{"id", openCamera(installation, binding, fps)}};
    auto group = QSharedPointer<DesktopCameraConsumers>::create();
    group->watchKey = key;
    group->entity = entity;
    group->registry = registry;
    group->fps = fps;
    const auto token = newId();
    group->joinedAfter.insert(token, 0);
    const auto id = send(installation, "camera_open",
                         {{"binding", QJsonObject::fromVariantMap(ref)}, {"fps", fps}}, group);
    return {{"id", id}, {"consumer", token}};
}

void DesktopHomeAssistant::releaseCamera(const QString &id, const QString &consumer) {
    const auto it = pending_.constFind(id);
    if (it == pending_.cend() || !it->consumers) return;
    const auto group = it->consumers;
    if (!group->joinedAfter.remove(consumer)) return;
    if (group->joinedAfter.isEmpty()) {
        cancelPending(id);
        return;
    }
    const auto outstanding = it->camera.pendingSequences();
    for (const int seq : outstanding)
        if (seq && group->orphaned(seq)) ackCamera(id, seq);
}

void DesktopHomeAssistant::revokeCameraConsumers(const QString &installation, const QString &watchKey) {
    const auto ids = pending_.keys();
    for (const auto &id : ids) {
        const auto it = pending_.constFind(id);
        if (it == pending_.cend() || it->installation != installation || !it->consumers ||
            it->consumers->watchKey != watchKey) continue;
        cancelPending(id);
        emit result(id, false, {{"message", "Camera access changed."}, {"code", "forbidden"}});
    }
}

void DesktopHomeAssistant::ackCamera(const QString &id, int sequence) {
    acceptCameraFrame(id, {}, sequence);
}

void DesktopHomeAssistant::presentCameraFrame(const QString &id, const QString &consumer, int sequence) {
    const auto it = pending_.constFind(id);
    if (it == pending_.cend() || it->op != "camera_open" || sequence <= 0 ||
        sequence > it->camera.latestSequence() || (it->consumers && consumer.isEmpty())) return;
    // Each tile keeps only the newest JPEG. Release credit for older packets
    // only once a decoder can take another. A late joiner cannot retire a
    // packet from before it joined, even if it has already decoded a newer one.
    // Snapshot the two numbers because a synchronous ACK may remove the job.
    const auto waiting = it->camera.pendingSequences();
    for (int seq : waiting)
        if (seq && seq <= sequence) acceptCameraFrame(id, consumer, seq);
}

void DesktopHomeAssistant::acceptCameraFrame(const QString &id, const QString &consumer, int sequence) {
    auto it = pending_.find(id);
    if (it == pending_.end() || it->op != "camera_open" || it->deadline.hasExpired() ||
        (it->consumers ? !it->consumers->eligible(consumer, sequence) : !consumer.isEmpty()) ||
        !it->camera.acknowledge(sequence))
        return;
    // Credit updates never consume an ordinary request slot or expect a reply.
    emit request(it->installation, it->route, {{"type", "desktop_request"}, {"op", "camera_ack"},
                                               {"id", newId()}, {"target", id}, {"seq", sequence}});
}

int DesktopHomeAssistant::maximumActionTemplates() const {
    return DesktopLayoutYaml::maximumActionTemplates;
}

QString DesktopHomeAssistant::actWithTemplates(const QString &installation, const QVariantMap &binding,
        const QString &action, const QVariantMap &data, const QVariantMap &expressions) {
    if (expressions.size() > maximumActionTemplates()) {
        const auto id = newId();
        failLater(id, QString("Use at most %1 action templates. Other fields can use literal values.").arg(maximumActionTemplates()));
        return id;
    }
    if (!houses_.value(installation).templates) {
        const auto id = newId();
        failLater(id, "Reconnect to a Home Assistant integration with widget template support.");
        return id;
    }
    return send(installation, "action", {{"binding", QJsonObject::fromVariantMap(reference(binding))},
        {"action", action}, {"data", QJsonObject::fromVariantMap(data)}, {"templates", QJsonObject::fromVariantMap(expressions)}});
}

void DesktopHomeAssistant::acceptRows(const QString &installation, const QVariantMap &message) {
    auto house = houses_.find(installation);
    if (house == houses_.end()) return;
    QSet<QString> updated;
    QSet<QString> revokedCameras;
    const auto rows = message.value(QStringLiteral("rows")).toList();
    for (const auto &value : rows) {
        auto row = value.toMap();
        // Only a live PC sample may supply this flag. A mutating call would
        // detach the entire shared map even when the field is absent.
        if (row.contains(QStringLiteral("local"))) row.remove(QStringLiteral("local"));
        const auto registry = row.value(QStringLiteral("registry_id")).toString();
        if (!row.contains(QStringLiteral("available"))) {
            const auto state = row.value(QStringLiteral("state")).toString();
            row.insert(QStringLiteral("available"), !state.isEmpty() && state != "unavailable" && state != "unknown");
        }
        // Older companions echo a requested name on a denied lookup. A
        // real offline entity still has a domain and a state in HA.
        if (!row.value(QStringLiteral("available")).toBool()
                && row.value(QStringLiteral("domain")).toString().isEmpty()
                && row.value(QStringLiteral("state")).toString() == QLatin1String("unavailable"))
            row.insert(QStringLiteral("state_present"), false);
        const auto apply = [&](const QString &key) {
            if (key.isEmpty()) return;
            auto it = house->readings.find(key);
            if (it == house->readings.end()) return;
            house->snapshotMissing.remove(key);
            QVariantMap origin;
            const auto localId = row.value(QStringLiteral("local_reading_id")).toString();
            if (!pc_.isEmpty() && !localId.isEmpty() && localId.size() <= 256 && !registry.isEmpty()
                    && row.value("local_pc").toString() == pc_ && row.value("integration") == "what"
                    && (row.value("domain") == "sensor" || row.value("domain") == "binary_sensor")) {
                for (const auto *field : {"local_pc", "local_reading_id", "entity_id", "registry_id", "name", "domain", "integration", "icon"})
                    if (row.contains(field)) origin.insert(field, row.value(field));
            }
            if (it->origin != origin) {
                it->origin = origin;
                it->sample.clear();
            }
            if (it->binding.contains(QStringLiteral("registry_id"))) rememberOrigin(installation, key, origin);
            if (it->row == row) return;
            if (it->row.value("domain") == "camera" && (!row.value("available").toBool()
                || row.value("domain") != "camera" || row.value("registry_id") != it->row.value("registry_id")
                || row.value("entity_id") != it->row.value("entity_id")))
                revokedCameras.insert(key);
            it->row = row;
            updated.insert(key);
        };
        if (row.contains(QStringLiteral("template_id"))) {
            apply(row.value(QStringLiteral("template_id")).toString());
        } else {
            // Older companions echo both keys on a failed registry lookup.
            // That name can already belong to a different live entity. A
            // resolved offline entity still has a domain, and oversized rows
            // carry an explicit message instead of a lookup failure.
            const bool unresolvedRegistry = !registry.isEmpty() && !row.value("available").toBool()
                && !row.contains("domain") && !row.contains("message");
            const auto name = row.value(QStringLiteral("entity_id")).toString();
            // A legacy revocation for the current identity must also clear
            // any history cached by the name-only watch.
            if (!unresolvedRegistry) {
                apply(name);
            } else if (!name.isEmpty()) {
                const auto named = house->readings.constFind(name);
                if (named != house->readings.cend() && named->row.value("registry_id").toString() == registry)
                    apply(name);
            }
            apply(registry);
        }
    }
    if (message.value("snapshot_complete").toBool()) {
        const QVariantMap unavailable{{"available", false}, {"state", "unavailable"},
                                      {"message", message["message"].toString()}};
        for (const auto &key : std::exchange(house->snapshotMissing, {})) {
            auto it = house->readings.find(key);
            if (it != house->readings.end() && it->row != unavailable) {
                if (it->row.value("domain") == "camera") revokedCameras.insert(key);
                it->row = unavailable;
                it->origin.clear();
                it->sample.clear();
                if (it->binding.contains("registry_id")) rememberOrigin(installation, key, {});
                updated.insert(it.key());
            }
        }
    }
    if (house->snapshotMissing.isEmpty() && snapshotDeadlines_.remove(installation))
        updateDeadlineTimer();
    for (const auto &key : revokedCameras) revokeCameraConsumers(installation, key);
    for (const auto &key : updated) notifyReading(installation, key);
    if (!updated.isEmpty()) emit readingsChanged(installation);
}

void DesktopHomeAssistant::receiveMessage(const QString &installation, const QString &route,
                                         const QVariantMap &message) {
    auto house = houses_.find(installation);
    if (house == houses_.end() || route.isEmpty() || route != house->route) return;
    if (message["type"] == "desktop_ready") {
        auto base = QUrl(message["web_url"].toString(), QUrl::StrictMode);
        if (!base.isValid() || (base.scheme() != "http" && base.scheme() != "https") ||
            base.host().isEmpty() || base.authority().contains('@') || base.hasQuery() || base.hasFragment()) {
            base = QUrl{};
        }
        const bool templates = message.value("widget_templates").toBool();
        const bool cameraStream = QJsonValue::fromVariant(message.value("camera_stream")).toBool();
        const bool dashboardImport = QJsonValue::fromVariant(message.value("dashboard_import")).toBool();
        if (base != house->webBase || templates != house->templates || cameraStream != house->cameraStream ||
            dashboardImport != house->dashboardImport) {
            const bool cameraRevoked = house->cameraStream && !cameraStream;
            const bool dashboardRevoked = house->dashboardImport && !dashboardImport;
            house->dashboardImport = dashboardImport;
            house->cameraStream = cameraStream;
            house->templates = templates;
            house->webBase = base;
            if (cameraRevoked || dashboardRevoked) {
                const auto ids = pending_.keys();
                for (const auto &id : ids) {
                    const auto job = pending_.constFind(id);
                    if (job == pending_.cend() || job->installation != installation) continue;
                    if (cameraRevoked && job->op == "camera_open") {
                        cancelPending(id);
                        failLater(id, interrupted("camera_open"), "stream_unavailable");
                    } else if (dashboardRevoked && DesktopDashboardRead::isRequest(job->op)) {
                        cancel(id);
                        failLater(id, "Home Assistant revoked dashboard access for this PC.", "dashboard_unavailable");
                    }
                }
            }
            emit installationsChanged();
        }
        return;
    }
    const auto id = message["id"].toString();
    if (message["type"] == "desktop_states") {
        if (!id.isEmpty() && id == house->subscription) acceptRows(installation, message);
        return;
    }
    const auto it = pending_.find(id);
    if (it == pending_.end() || it->installation != installation || it->route != route) return;
    if (message["type"] == "desktop_camera") {
        if (it->op != "camera_open" || !house->cameraStream || it->deadline.hasExpired()) return;
        const int sequence = QJsonValue::fromVariant(message.value("seq")).toInt();
        const auto image = message.value("image").toString();
        if (!it->camera.canReceive(sequence) || !DesktopCameraFlow::validUri(image)) return;
        it->camera.receive(sequence);
        it->deadline.setRemainingTime(DesktopCameraFlow::frameTimeout);
        emit cameraFrame(id, sequence, image);
        return;
    }
    if (message["type"] != "desktop_result") return;
    if (DesktopDashboardRead::isRequest(it->op) && it->deadline.hasExpired())
        return; // Let the deadline timer cancel the read and issue one timeout.
    const auto job = it.value();
    const auto &op = job.op;
    pending_.erase(it);
    updateDeadlineTimer();
    if (!house->detailQueue.isEmpty()) scheduleDetails();
    if (DesktopDashboardRead::isRequest(op)) {
        const auto ok = QJsonValue::fromVariant(message.value("ok"));
        const auto key = op == "dashboard_list" ? "dashboards" : "views";
        if (!ok.isBool() || (ok.toBool() &&
            message.value("data").toMap().value(key).typeId() != QMetaType::QVariantList)) {
            emit result(id, false, {{"code", "invalid_dashboard"}, {"message", "Invalid dashboard response."}});
            return;
        }
    }
    if (op == "detail" && !message["ok"].toBool()) {
        auto response = message;
        // Older integrations describe transient failures with these exact messages.
        if (!response.contains("code")) {
            const auto reason = response.value("message").toString();
            if (reason == "Home Assistant is busy. Try again.") response.insert("code", "busy");
            else if (reason == "Home Assistant did not respond in time.") response.insert("code", "timeout");
        }
        if (response.value("code") == "busy" && job.detail.busyReplies < 5) {
            auto read = job.detail;
            const int backoff = 250 * (1 << read.busyReplies);
            ++read.busyReplies;
            house->nextDetail = QDeadlineTimer(qMax(backoff, int(house->nextDetail.remainingTime())));
            house->detailQueue.append(read);
            scheduleDetails(backoff);
        } else {
            emit result(id, false, response);
        }
        return;
    }
    if (op == "subscribe") {
        if (house->requestedSubscription != id) return;
        if (!message["ok"].toBool()) {
            retrySubscription(installation, id);
            return;
        }
        house->requestedSubscription.clear();
        house->retryDelayMs = 250;
        // Track the set the peer accepted. If the last widget closed in
        // flight, the next flush still needs to send an empty subscription.
        house->subscription = house->requestedKeys.isEmpty() ? QString() : id;
        // Older integrations send explicit unavailable rows but no end marker.
        // Never infer a removal from the first packet of a multipart snapshot.
        house->snapshotMissing = std::exchange(house->requestedKeys, {});
        // Only a peer explicitly promising another chunk is subject to
        // this deadline. Legacy companions do not send completion markers.
        const auto complete = QJsonValue::fromVariant(message.value("snapshot_complete"));
        if (complete.isBool() && !complete.toBool() && !house->snapshotMissing.isEmpty())
            snapshotDeadlines_.insert(installation, QDeadlineTimer(20000));
        else
            snapshotDeadlines_.remove(installation);
        updateDeadlineTimer();
        acceptRows(installation, message);
        return;
    }
    emit result(id, op != "camera_open" && message["ok"].toBool(), message);
    if (op == "camera_open") emit cameraSlotReleased(job.installation);
}

void DesktopHomeAssistant::cancel(const QString &id) {
    const auto it = pending_.constFind(id);
    if (it != pending_.cend() && it->consumers) return;
    cancelPending(id);
}

void DesktopHomeAssistant::cancelPending(const QString &id) {
    detailReplies_.remove(id);
    auto it = pending_.find(id);
    if (it == pending_.end()) {
        for (auto &home : houses_)
            if (home.detailQueue.removeIf([&id](const DetailRead &read) { return read.message["id"] == id; })) return;
        return;
    }
    if (it->op != "detail" && it->op != "search" && it->op != "camera_open" &&
        !DesktopDashboardRead::isRequest(it->op)) return;
    const auto job = pending_.take(id);
    // A service call may already have changed the house. Only cancellable reads
    // get a cancellation frame; actions keep their original result correlation.
    emit request(job.installation, job.route, {{"type", "desktop_request"}, {"op", "cancel"},
                                              {"id", newId()}, {"target", id}});
    if (job.op == "camera_open") emit cameraSlotReleased(job.installation);
    updateDeadlineTimer();
    scheduleDetails();
}

