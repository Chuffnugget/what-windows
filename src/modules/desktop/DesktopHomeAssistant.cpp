#include "DesktopHomeAssistant.h"

#include <QDesktopServices>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonArray>
#include <utility>
#include <QUuid>

namespace {
constexpr int maximumWatches = 128;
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
}

DesktopHomeAssistant::DesktopHomeAssistant(QObject *parent) : QObject(parent) {
    flushTimer_.setSingleShot(true);
    flushTimer_.setInterval(40);
    connect(&flushTimer_, &QTimer::timeout, this, &DesktopHomeAssistant::flushSubscriptions);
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
            if (job.op == "subscribe" && houses_.value(job.installation).subscription == id)
                acceptRows(job.installation, {{"message", reason}}, true);
            emit result(id, false, {{"message", reason}});
        }
        if (pending_.isEmpty()) deadlineTimer_.stop();
    });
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
                                    {"templates", it->templates}, {"webAvailable", !it->webBase.isEmpty()}, {"lastSeenMs", it->lastSeen}});
    }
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
        if (!house.enabled && !house.route.isEmpty()) setRoute(id, {});
    }
    for (const auto &id : std::as_const(order_)) {
        if (order.contains(id)) continue;
        setRoute(id, {});
        retire(id);
        houses_.remove(id);
        dirty_.remove(id);
        watches_.removeIf([&id](auto it) { return it.value().first == id; });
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
    if (changed) emit installationsChanged();
}

void DesktopHomeAssistant::setRoute(const QString &installation, const QString &route) {
    auto it = houses_.find(installation);
    if (it == houses_.end() || it->route == route || (!it->enabled && !route.isEmpty())) return;
    retire(installation);
    it->route = route;
    it->templates = false;
    it->webBase = QUrl{};
    it->subscription.clear();
    const auto keys = it->readings.keys();
    for (auto &reading : it->readings)
        reading.row.clear();
    if (!route.isEmpty()) {
        it->connected = true;
        if (!keys.isEmpty()) scheduleSubscription(installation);
    }
    emit installationsChanged();
    for (const auto &key : keys) emit stateChanged(installation, key);
}

void DesktopHomeAssistant::failLater(const QString &id, const QString &reason) {
    QTimer::singleShot(0, this, [this, id, reason] { emit result(id, false, {{"message", reason}}); });
}

void DesktopHomeAssistant::retire(const QString &installation) {
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (it->installation != installation) { ++it; continue; }
        failLater(it.key(), interrupted(it->op));
        it = pending_.erase(it);
    }
    if (pending_.isEmpty()) deadlineTimer_.stop();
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
    if (!house->readings.contains(key) && house->readings.size() >= maximumWatches)
        return {{"atCapacity", true}};
    if (!house->readings.contains(key)) {
        const auto ref = reference(binding);
        const auto bytes = QJsonDocument(QJsonObject::fromVariantMap(ref)).toJson(QJsonDocument::Compact).size() + 1;
        if (house->bindingBytes + bytes > 60000)
            return {{"atCapacity", true}};
        auto &reading = house->readings[key];
        reading.binding = ref;
        reading.bindingBytes = bytes;
        house->bindingBytes += bytes;
        scheduleSubscription(installation);
    }
    ++house->readings[key].references;
    const auto handle = newId();
    watches_.insert(handle, {installation, key});
    return {{"handle", handle}};
}

void DesktopHomeAssistant::unwatch(const QString &handle) {
    const auto where = watches_.take(handle);
    auto house = houses_.find(where.first);
    if (house == houses_.end()) return;
    auto it = house->readings.find(where.second);
    if (it != house->readings.end() && --it->references == 0) {
        house->bindingBytes -= it->bindingBytes;
        house->readings.erase(it);
        scheduleSubscription(where.first);
        emit watchCapacityAvailable(where.first);
    }
}

QVariantMap DesktopHomeAssistant::state(const QString &installation, const QVariantMap &binding) const {
    const auto house = houses_.constFind(installation);
    if (house == houses_.cend()) return {};
    const auto it = house->readings.constFind(bindingKey(binding));
    if (it == house->readings.cend()) return {};
    if (!it->row.isEmpty() || !house->route.isEmpty()) return it->row;
    return {{"available", false}, {"state", "unavailable"}};
}

void DesktopHomeAssistant::scheduleSubscription(const QString &installation) {
    dirty_.insert(installation);
    if (!flushTimer_.isActive()) flushTimer_.start();
}

void DesktopHomeAssistant::flushSubscriptions() {
    const auto dirty = std::exchange(dirty_, {});
    for (const auto &id : dirty) {
        auto it = houses_.find(id);
        if (it == houses_.end() || it->route.isEmpty() ||
            (it->readings.isEmpty() && it->subscription.isEmpty())) continue;
        QJsonArray bindings;
        for (const auto &reading : std::as_const(it->readings)) {
            if (it->templates || !reading.binding.contains("template"))
                bindings.append(QJsonObject::fromVariantMap(reading.binding));
        }
        send(id, "subscribe", {{"bindings", bindings}});
    }
}

QString DesktopHomeAssistant::send(const QString &installation, const QString &op, QJsonObject parameters) {
    const auto id = newId();
    auto house = houses_.find(installation);
    if (house == houses_.end() || !house->enabled || house->route.isEmpty()) {
        const bool connected = house != houses_.end() && house->enabled && house->connected;
        failLater(id, connected ? "Enable WHAT Desktop access in this installation's integration options and check its version."
                                : "This Home Assistant installation is offline or disabled.");
        return id;
    }
    qsizetype count = 0;
    for (const auto &job : std::as_const(pending_))
        if (job.installation == installation) ++count;
    if (count >= 60 && op != "subscribe") {
        failLater(id, "Too many requests are waiting for this installation.");
        return id;
    }
    if (op == "subscribe") {
        pending_.remove(house->subscription);
        house->subscription = id;
    }
    parameters.insert("id", id);
    parameters.insert("op", op);
    parameters.insert("type", "desktop_request");
    pending_.insert(id, {installation, house->route, op, QDeadlineTimer(20000)});
    if (!deadlineTimer_.isActive()) deadlineTimer_.start();
    emit request(installation, house->route, parameters);
    return id;
}

QString DesktopHomeAssistant::search(const QString &installation, const QString &query, const QString &kind,
                                     int offset, const QString &area, const QString &domain) {
    QJsonObject filters{{"query", query.left(128)}, {"kind", kind}, {"offset", qMax(0, offset)}, {"limit", 25}};
    if (!area.isEmpty())
        filters.insert("area", area.left(256));
    if (!domain.isEmpty())
        filters.insert("domain", domain.left(128));
    return send(installation, "search", filters);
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

QString DesktopHomeAssistant::actWithTemplates(const QString &installation, const QVariantMap &binding,
        const QString &action, const QVariantMap &data, const QVariantMap &expressions) {
    if (!houses_.value(installation).templates) {
        const auto id = newId();
        failLater(id, "Reconnect to a Home Assistant integration with widget template support.");
        return id;
    }
    return send(installation, "action", {{"binding", QJsonObject::fromVariantMap(reference(binding))},
        {"action", action}, {"data", QJsonObject::fromVariantMap(data)}, {"templates", QJsonObject::fromVariantMap(expressions)}});
}

void DesktopHomeAssistant::acceptRows(const QString &installation, const QVariantMap &message, bool snapshot) {
    auto house = houses_.find(installation);
    if (house == houses_.end()) return;
    QSet<QString> updated;
    QSet<QString> received;
    for (const auto &value : message.value("rows").toList()) {
        auto row = value.toMap();
        const auto entity = row.value("entity_id").toString();
        const auto registry = row.value("registry_id").toString();
        const auto state = row.value("state").toString();
        if (!row.contains("available"))
            row.insert("available", !state.isEmpty() && state != "unavailable" && state != "unknown");
        QStringList rowKeys{entity, registry};
        if (row.contains("template_id"))
            rowKeys = {row.value("template_id").toString()};
        for (const auto &key : rowKeys) {
            auto it = house->readings.find(key);
            if (it == house->readings.end() || key.isEmpty()) continue;
            received.insert(key);
            if (it->row == row) continue;
            it->row = row;
            updated.insert(key);
        }
    }
    if (snapshot) {
        const QVariantMap unavailable{{"available", false}, {"state", "unavailable"},
                                      {"message", message["message"].toString()}};
        for (auto it = house->readings.begin(); it != house->readings.end(); ++it) {
            if (!received.contains(it.key()) && it->row != unavailable) {
                it->row = unavailable;
                updated.insert(it.key());
            }
        }
    }
    for (const auto &key : updated) emit stateChanged(installation, key);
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
        if (base != house->webBase || templates != house->templates) {
            house->templates = templates;
            house->webBase = base;
            emit installationsChanged();
        }
        return;
    }
    const auto id = message["id"].toString();
    if (message["type"] == "desktop_states") {
        if (!id.isEmpty() && id == house->subscription) acceptRows(installation, message, false);
        return;
    }
    const auto it = pending_.find(id);
    if (message["type"] != "desktop_result" || it == pending_.end() ||
        it->installation != installation || it->route != route) return;
    const auto op = it->op;
    pending_.erase(it);
    if (pending_.isEmpty()) deadlineTimer_.stop();
    if (op == "subscribe") {
        if (house->subscription == id) {
            if (house->readings.isEmpty()) house->subscription.clear();
            acceptRows(installation, message, true);
        }
        return;
    }
    emit result(id, message["ok"].toBool(), message);
}

void DesktopHomeAssistant::cancel(const QString &id) {
    auto it = pending_.find(id);
    if (it == pending_.end() || (it->op != "detail" && it->op != "search")) return;
    const auto job = pending_.take(id);
    // A service call may already have changed the house. Only cancellable reads
    // get a cancellation frame; actions keep their original result correlation.
    emit request(job.installation, job.route, {{"type", "desktop_request"}, {"op", "cancel"},
                                              {"id", newId()}, {"target", id}});
    if (pending_.isEmpty()) deadlineTimer_.stop();
}

