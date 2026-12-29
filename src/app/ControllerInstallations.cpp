#include "Controller.h"
#include "InstallationConfig.h"
#include <QHostInfo>
#include <QRandomGenerator>
#include <QUuid>
#include <QColor>
#include <algorithm>
#include <cmath>

namespace {
using InstallationConfig::credentialKey;

QString newPairingToken() {
    QByteArray bytes(32, Qt::Uninitialized);
    for (int i = 0; i < bytes.size(); i += 4) {
        const auto value = QRandomGenerator::system()->generate();
        memcpy(bytes.data() + i, &value, 4);
    }
    return QString::fromLatin1(bytes.toHex());
}
} // namespace

void Controller::initialiseInstallations() {
    if (!settings.contains("connections/installations")) {
        auto mqtt = settings.value("mqtt/options").toMap();
        for (const auto *key : {"username", "ca", "certificate", "key"})
            if (!mqtt.contains(key))
                mqtt[key] = QString();
        if (!mqtt.contains("tls"))
            mqtt["tls"] = true;
        if (!mqtt.contains("port"))
            mqtt["port"] = 8883;
        if (!mqtt.contains("scope"))
            mqtt["scope"] = "cloud";
        const bool useMqtt = mqtt.value("enabled").toBool() && settings.value("mqtt/preferred").toBool();
        const auto id = QUuid::createUuid().toString(QUuid::Id128);
        QVariantMap definition{{"id", id},
                               {"name", "Home Assistant"},
                               {"type", useMqtt ? "mqtt" : "api"},
                               {"enabled", !useMqtt || !settings.value("mqtt/paused").toBool()},
                               {"controls", true},
                               {"url", settings.value("remote/enabled").toBool()
                                           ? settings.value("remote/url").toString()
                                           : QString()},
                               {"mqtt", mqtt}};
        QVariantMap credentials{{"token", token.isEmpty()
            ? QByteArray::fromBase64(settings.value("token").toByteArray())
            : protectSecret(token.toLatin1())}};
        if (settings.contains("mqtt/password"))
            credentials["password"] = settings.value("mqtt/password");
        settings.setValue(credentialKey(id), credentials);
        QVariantList entries{definition};
        // Keep an unused, configured route as a disabled entry for review. It gets
        // a separate token, so enabling it cannot impersonate the existing pairing.
        const bool otherConfigured = useMqtt ? !settings.value("remote/url").toString().isEmpty()
                                             : !mqtt.value("host").toString().isEmpty();
        if (otherConfigured) {
            const auto otherId = QUuid::createUuid().toString(QUuid::Id128);
            definition["id"] = otherId;
            definition["name"] = useMqtt ? "Previous Home Assistant API" : "Previous MQTT Broker";
            definition["type"] = useMqtt ? "api" : "mqtt";
            definition["url"] = settings.value("remote/url").toString();
            definition["enabled"] = false;
            credentials["token"] = protectSecret(newPairingToken().toLatin1());
            settings.setValue(credentialKey(otherId), credentials);
            entries.append(definition);
        }
        settings.setValue("connections/installations", entries);
        scheduleSettingsFlush();
    }
    auto savedHomes = settings.value("connections/installations").toList();
    bool recovered = false;
    for (auto &value : savedHomes) {
        auto row = QJsonObject::fromVariantMap(value.toMap());
        const auto key = credentialKey(row["id"].toString());
        auto credentials = settings.value(key).toMap();
        const auto fallback = credentials.take("transportFallback").toString();
        if (!fallback.isEmpty()) {
            // Only the transport was tentative. Never restore old permissions,
            // tokens, addresses or broker secrets from a pre-edit snapshot.
            auto previous = row;
            previous["type"] = fallback;
            if (row["enabled"].toBool() && InstallationConfig::validate(previous).isEmpty()) {
                row = previous;
                value = row.toVariantMap();
                recovered = true;
                log(tr("Interrupted connection change. Restored %1 for %2.")
                        .arg(fallback == "mqtt" ? "MQTT" : "Home Assistant API", row["name"].toString()));
            }
            settings.setValue(key, credentials);
            scheduleSettingsFlush();
        }
        if (InstallationConfig::validate(row).isEmpty() &&
            !settings.contains(credentialKey(row["id"].toString()))) {
            settings.setValue(credentialKey(row["id"].toString()),
                              QVariantMap{{"token", protectSecret(newPairingToken().toLatin1())}});
            scheduleSettingsFlush();
        }
    }
    if (recovered)
        settings.setValue("connections/installations", savedHomes);
    connect(&server, &NetworkService::installationState, this, [this](const QString &id, QVariantMap state) {
        bool present = false;
        for (const auto &value : settings.value("connections/installations").toList())
            present |= value.toMap().value("id").toString() == id;
        if (!present || installationStates.value(id) == state)
            return;
        if (!state.value("switching").toBool() && state.value("clients").toInt() > 0) {
            const auto key = credentialKey(id);
            auto credentials = settings.value(key).toMap();
            const auto fallback = credentials.value("transportFallback").toString();
            // A queued state or the candidate's authentication is insufficient.
            // The network worker records activation against the current identity.
            if (!fallback.isEmpty() && fallback != state.value("activeType").toString() &&
                server.verifiedTransport(id) == state.value("activeType").toString()) {
                credentials.remove("transportFallback");
                settings.setValue(key, credentials);
                scheduleSettingsFlush();
            }
        }
        auto previous = installationStates.value(id);
        installationStates[id] = state;
        if (previous.value("clients") != state.value("clients") || previous.value("feedback") != state.value("feedback"))
            refreshHaEntityLookup(haEntityLookup.value("sources").toMap());
        emit installationsChanged();
        previous.remove("lastCommunication");
        state.remove("lastCommunication");
        // Reply timestamps have their own notifier; do not rebuild every UI status
        // binding on each heartbeat. Connection changes still refresh the overview.
        if (previous != state)
            emit changed();
    });
    connect(
        &server, &NetworkService::installationTransportFailed, this,
        [this](const QString &id, const QString &requested, const QString &retained, const QString &message,
               quint64 attempt) {
            // A newer attempt can request the same type while this timeout is queued.
            if (!attempt || server.transportAttempt(id) != attempt)
                return;
            for (const auto &value : settings.value("connections/installations").toList()) {
                auto row = value.toMap();
                if (row["id"] == id && row["type"] == requested) {
                    row["type"] = retained;
                    saveInstallation(row);
                    log(message);
                    break;
                }
            }
        });
    applyInstallations();
}

QVariantList Controller::installations() const {
    QVariantList result;
    for (const auto &value : settings.value("connections/installations").toList()) {
        auto row = value.toMap();
        const auto id = row.value("id").toString();
        const auto state = installationStates.value(id);
        row["hasPassword"] = settings.value(credentialKey(id)).toMap().contains("password");
        row["state"] = state;
        row["connected"] = settings.value("service_enabled", true).toBool() &&
                           row.value("enabled").toBool() && state.value("clients").toInt() > 0;
        row["status"] = !row.value("enabled").toBool()                      ? "Disabled"
                        : !settings.value("service_enabled", true).toBool() ? "Sharing stopped"
                        : row.value("connected").toBool()
                            ? "Connected"
                            : state.value("status", "Waiting for Home Assistant").toString();
        result.append(row);
    }
    return result;
}

void Controller::refreshHaEntityLookup(const QVariantMap &sources) {
    if (sources.isEmpty())
        return;
    // Results belong to connected homes. A surviving connection keeps aggregate
    // feedback available, so discard each lost home's IDs before it reconnects.
    auto homes = installations();
    InstallationConfig::labelHomes(homes);
    QVariantMap active;
    QStringList all, messages;
    QVariantList entries;
    for (const auto &value : homes) {
        const auto row = value.toMap();
        const auto id = row.value("id").toString();
        if (!sources.contains(id) || !row.value("connected").toBool() ||
            !row.value("state").toMap().value("feedback").toBool())
            continue;
        const auto name = row.value("displayName").toString();
        const auto result = sources.value(id).toMap();
        active[id] = result;
        for (const auto &entity : result.value("entities").toStringList()) {
            entries.append(QVariantMap{{"entity", entity}, {"installation", name}});
            if (!all.contains(entity))
                all.append(entity);
        }
        const auto message = result.value("message").toString();
        if (!message.isEmpty())
            messages.append(name + ": " + message);
    }
    if (active.isEmpty() && !haEntityLookup.contains("sources"))
        return;
    const QVariantMap lookup{{"reading", haEntityLookup.value("reading")}, {"entities", all},
                             {"entries", entries}, {"sources", active}, {"message", messages.join('\n')}};
    if (haEntityLookup != lookup) {
        haEntityLookup = lookup;
        emit haEntityChanged();
    }
}

QString Controller::defaultInstallationId() const {
    const auto rows = settings.value("connections/installations").toList();
    const auto preferred = settings.value("connections/default_installation").toString();
    for (const auto &row : rows) {
        if (!preferred.isEmpty() && row.toMap().value("id").toString() == preferred)
            return preferred;
    }
    return rows.value(0).toMap().value("id").toString();
}

bool Controller::setDefaultInstallation(const QString &id) {
    const auto rows = settings.value("connections/installations").toList();
    for (const auto &row : rows) {
        if (row.toMap().value("id").toString() == id && !id.isEmpty()) {
            if (defaultInstallationId() != id) {
                settings.setValue("connections/default_installation", id);
                scheduleSettingsFlush();
                emit installationConfigurationChanged();
            }
            return true;
        }
    }
    return false;
}

QVariantList Controller::installationConfiguration() const {
    auto entries = installations();
    InstallationConfig::labelHomes(entries);
    for (auto &value : entries) {
        auto row = value.toMap();
        for (const auto *key : {"state", "connected", "status"})
            row.remove(key);
        row["brokerRevision"] = brokerRevisions.value(row.value("id").toString());
        row["colour"] =
            settings.value("ui/installationColours").toMap().value(row.value("id").toString(), "#59c6f5");
        value = row;
    }
    return entries;
}

QVariantMap Controller::installationStatus() const {
    QVariantMap result;
    for (const auto &value : installations()) {
        const auto row = value.toMap();
        auto state = row.value("state").toMap();
        state["status"] = row.value("status");
        state["connected"] = row.value("connected");
        result[row.value("id").toString()] = state;
    }
    return result;
}

void Controller::ensureInstallationColours() {
    const auto saved = settings.value("ui/installationColours").toMap();
    QVariantMap colours;
    QSet<QString> used;
    const auto entries = settings.value("connections/installations").toList();
    for (const auto &value : entries) {
        const auto id = value.toMap().value("id").toString();
        const QColor colour(saved.value(id).toString());
        if (colour.isValid() && !used.contains(colour.name())) {
            colours[id] = colour.name();
            used.insert(colour.name());
        }
    }
    const QStringList palette{"#59c6f5", "#f5b45c", "#bd8ce8", "#76d4a0",
                              "#f28c9a", "#74d8d5", "#ddd077", "#9fa8ff"};
    int next = 0;
    for (const auto &value : entries) {
        const auto id = value.toMap().value("id").toString();
        if (colours.contains(id))
            continue;
        QString colour;
        do {
            colour = next < palette.size()
                         ? palette[next]
                         : QColor::fromHslF(std::fmod(next * 0.61803398875, 1.0),
                                            0.50 + (next / 360 % 10) * 0.04, 0.60 + (next / 3600 % 6) * 0.035)
                               .name();
            ++next;
        } while (used.contains(colour));
        colours[id] = colour;
        used.insert(colour);
    }
    // Keep each colour through renames, deletions of other entries and restarts.
    if (colours != saved) {
        settings.setValue("ui/installationColours", colours);
        scheduleSettingsFlush();
    }
}

void Controller::applyInstallations() {
    ensureInstallationColours();
    QJsonArray definitions;
    for (const auto &value : settings.value("connections/installations").toList()) {
        auto definition = QJsonObject::fromVariantMap(value.toMap());
        const auto id = definition["id"].toString();
        const auto validation = InstallationConfig::validate(definition);
        try {
            if (!validation.isEmpty())
                throw std::runtime_error("Invalid installation configuration");
            const auto credentials = settings.value(credentialKey(id)).toMap();
            if (credentials.contains("transportFallback"))
                definition["transportFallback"] = credentials.value("transportFallback").toString();
            definition["token"] =
                QString::fromLatin1(unprotectSecret(credentials.value("token").toByteArray()));
            auto mqtt = definition["mqtt"].toObject();
            if (credentials.contains("password"))
                mqtt["password"] = QString::fromUtf8(unprotectSecret(credentials["password"].toByteArray()));
            definition["mqtt"] = mqtt;
        } catch (const std::exception &) {
            definition["enabled"] = false;
            const auto error =
                validation.isEmpty()
                    ? "Pairing credentials unavailable. Replace this installation's token in Pair This PC, "
                      "re-enter its MQTT password if used, then reconfigure its existing Home Assistant entry."
                    : validation;
            definition["configurationError"] = error;
            installationStates[id] = {{"status", error}};
        }
        QUrl endpoint(definition["url"].toString());
        if (!endpoint.isEmpty()) {
            endpoint.setScheme("wss");
            endpoint.setPath("/api/what/connect");
        }
        definition["endpoint"] = testMode ? QString() : endpoint.toString();
        definitions.append(definition);
    }
    server.setInstallations(definitions);
    refreshHaEntityLookup(haEntityLookup.value("sources").toMap());
    emit installationConfigurationChanged();
    emit installationsChanged();
    emit changed();
}

QString Controller::routeChangeNotice(const QString &id, bool allowLan, const QString &url) const {
    if (id.isEmpty()) return {};
    for (const auto &entry : settings.value("connections/installations").toList()) {
        const auto home = entry.toMap();
        if (home.value("id").toString() != id) continue;
        const bool hadEndpoint = !home.value("url").toString().trimmed().isEmpty();
        if (!hadEndpoint && firstRunWizard && !settings.value("service_enabled", true).toBool())
            return {};
        if (!allowLan && home.value("allowLan", true).toBool() && !url.trimmed().isEmpty())
            return tr("Cloud only disconnects LAN immediately. If this PC is already paired, first save LAN and cloud "
                      "while connected and verify remote access in Home Assistant. To switch immediately, "
                      "reconfigure the existing WHAT entry in Home Assistant using WHAT API, the same pairing "
                      "details and a blank PC address.");
        // Saving dual routes does not teach a blank-host HA entry a LAN
        // address. Require consent even after the intermediate dual save.
        if (allowLan && hadEndpoint && url.trimmed().isEmpty())
            return tr("LAN only removes the cloud address immediately. Verify that a direct connection works "
                      "first. If this PC was paired without an address, reconfigure the existing WHAT entry "
                      "in Home Assistant with this PC’s address and port before switching.");
    }
    return {};
}

bool Controller::saveInstallation(const QVariantMap &input, const QString &password, bool clearPassword) {
    auto definition = InstallationConfig::sanitise(QJsonObject::fromVariantMap(input));
    QString id = definition["id"].toString();
    auto values = settings.value("connections/installations").toList();
    int index = -1;
    for (int i = 0; i < values.size(); ++i)
        if (values[i].toMap().value("id").toString() == id)
            index = i;
    if (id.isEmpty()) {
        id = QUuid::createUuid().toString(QUuid::Id128);
        definition["id"] = id;
    } else if (index < 0) {
        installationFailure = "This installation was removed. Add a new installation instead.";
        emit installationsChanged();
        return false;
    }
    definition["name"] = definition["name"].toString().trimmed();
    definition["url"] = definition["url"].toString().trimmed();
    installationFailure = InstallationConfig::validate(definition);
    if (installationFailure.isEmpty())
        installationFailure = InstallationConfig::validateBrokerPassword(password, clearPassword);
    if (!installationFailure.isEmpty()) {
        emit installationsChanged();
        return false;
    }
    auto credentials = settings.value(credentialKey(id)).toMap();
    const bool hadPassword = credentials.contains("password");
    try {
        if (!credentials.contains("token"))
            credentials["token"] = protectSecret(newPairingToken().toLatin1());
        else
            unprotectSecret(credentials["token"].toByteArray());
        if (!password.isEmpty())
            credentials["password"] = protectSecret(password.toUtf8());
        else if (clearPassword || (index >= 0 && !InstallationConfig::sameBrokerAccount(
                     QJsonObject::fromVariantMap(values[index].toMap().value("mqtt").toMap()),
                     definition["mqtt"].toObject())))
            credentials.remove("password");
    } catch (const std::exception &) {
        installationFailure = "Windows could not protect the installation credentials. Nothing was saved.";
        emit installationsChanged();
        return false;
    }
    // Persist the retained transport in the same local settings transaction
    // as the edit. It must never appear in a portable backup or fresh pairing.
    auto fallback = server.verifiedTransport(id);
    if (fallback.isEmpty())
        fallback = credentials.value("transportFallback").toString();
    credentials.remove("transportFallback");
    if (index >= 0 && definition["enabled"].toBool() && !fallback.isEmpty() && fallback != definition["type"].toString()) {
        auto previous = definition;
        previous["type"] = fallback;
        if (!InstallationConfig::validate(previous).isEmpty()) {
            installationFailure = tr("Keep the current broker configured until the new connection is verified.");
            emit installationsChanged();
            return false;
        }
        credentials["transportFallback"] = fallback;
    }
    if (index < 0)
        values.append(definition.toVariantMap());
    else
        values[index] = definition.toVariantMap();
    settings.setValue(credentialKey(id), credentials);
    settings.setValue("connections/installations", values);
    // Another editor can replace an existing password without changing any
    // public connection field. Invalidate drafts only after a successful save.
    if (!password.isEmpty() || (hadPassword && !credentials.contains("password")))
        ++brokerRevisions[id];
    scheduleSettingsFlush();
    applyInstallations();
    log("Home Assistant installation saved: " + definition["name"].toString());
    emit installationSaved(id);
    return true;
}

bool Controller::setInstallationEnabled(const QString &id, bool enabled) {
    for (const auto &value : settings.value("connections/installations").toList()) {
        auto row = value.toMap();
        if (row.value("id").toString() == id) {
            row["enabled"] = enabled;
            return saveInstallation(row);
        }
    }
    return false;
}

bool Controller::deleteInstallation(const QString &id) {
    auto values = settings.value("connections/installations").toList();
    const auto count = values.size();
    values.removeIf([&](const QVariant &value) { return value.toMap().value("id").toString() == id; });
    if (values.size() == count)
        return false;
    settings.setValue("connections/installations", values);
    settings.remove(credentialKey(id));
    if (settings.value("connections/default_installation").toString() == id)
        settings.remove("connections/default_installation");
    installationStates.remove(id);
    brokerRevisions.remove(id);
    installationFailure.clear();
    scheduleSettingsFlush();
    applyInstallations();
    log("Home Assistant installation removed; its pairing access was revoked");
    return true;
}

bool Controller::copyInstallationToken(const QString &id) {
    const auto credentials = settings.value(credentialKey(id)).toMap();
    try {
        const auto token = QString::fromLatin1(unprotectSecret(credentials.value("token").toByteArray()));
        if (copyTextToClipboard(token))
            return true;
        installationFailure = "Windows could not copy the token to the clipboard. Try again.";
    } catch (const std::exception &) {
        installationFailure = "The pairing token could not be read. Use Replace Token to create a new one.";
    }
    emit installationsChanged();
    return false;
}

bool Controller::copyInstallationPairing(const QString &id) {
    for (const auto &value : settings.value("connections/installations").toList()) {
        const auto row = value.toMap();
        if (row.value("id").toString() != id)
            continue;
        try {
            const auto credentials = settings.value(credentialKey(id)).toMap();
            const auto secret =
                QString::fromLatin1(unprotectSecret(credentials.value("token").toByteArray()));
            if (copyTextToClipboard(QString(
                    "WHAT: %1\nInstallation: %2\nIP: %3\nPort: %4\nToken: %5\nSHA-256 fingerprint: %6\nDevice ID: %7")
                    .arg(QHostInfo::localHostName(), row.value("name").toString(),
                         info()["addresses"].toString())
                    .arg(activePort)
                    .arg(secret, fingerprint, deviceId)))
                return true;
            installationFailure = "Windows could not copy the pairing details to the clipboard. Try again.";
        } catch (const std::exception &) {
            installationFailure = "The pairing token could not be read. Use Replace Token to create a new one.";
        }
        emit installationsChanged();
        return false;
    }
    installationFailure = "This installation no longer exists.";
    emit installationsChanged();
    return false;
}

bool Controller::rotateInstallationToken(const QString &id) {
    const auto values = settings.value("connections/installations").toList();
    const bool exists = std::any_of(values.cbegin(), values.cend(), [&](const QVariant &value) {
        return value.toMap().value("id").toString() == id;
    });
    if (!exists) {
        installationFailure = "This installation no longer exists. No tokens were changed.";
        emit installationsChanged();
        return false;
    }

    // Replace only this secret. Keep the installation ID and broker password,
    // and leave every other installation's pairing untouched.
    const auto key = credentialKey(id);
    auto credentials = settings.value(key).toMap();
    credentials.remove("transportFallback");
    try {
        credentials["token"] = protectSecret(newPairingToken().toLatin1());
    } catch (const std::exception &) {
        installationFailure = "Windows could not protect the new pairing token. Nothing was changed.";
        emit installationsChanged();
        return false;
    }
    settings.setValue(key, credentials);
    installationFailure.clear();
    scheduleSettingsFlush();
    applyInstallations();
    log("Installation pairing token replaced. Reconfigure its existing Home Assistant entry.");
    return true;
}

void Controller::rotateToken() {
    QVariantMap replacements;
    try {
        for (const auto &value : settings.value("connections/installations").toList()) {
            const auto key = credentialKey(value.toMap().value("id").toString());
            auto credentials = settings.value(key).toMap();
            credentials.remove("transportFallback");
            credentials["token"] = protectSecret(newPairingToken().toLatin1());
            replacements[key] = credentials;
        }
    } catch (const std::exception &) {
        log("Windows could not protect the replacement pairing tokens. Nothing was changed.");
        return;
    }
    for (auto it = replacements.cbegin(); it != replacements.cend(); ++it)
        settings.setValue(it.key(), it.value());
    scheduleSettingsFlush();
    applyInstallations();
    log("All installation pairing tokens changed. Reconfigure each Home Assistant connection.");
}
