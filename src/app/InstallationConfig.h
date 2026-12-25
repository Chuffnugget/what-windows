#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QHash>
#include <QVariantList>
#include <QRegularExpression>
#include <QUrl>
#include <utility>

namespace InstallationConfig {
// These are presentation labels only. Profiles and pairing continue to use
// the stable installation ID and the original name.
inline void labelHomes(QVariantList &rows) {
    QHash<QString, QStringList> ids;
    for (const auto &value : std::as_const(rows)) {
        const auto row = value.toMap();
        ids[row["name"].toString().trimmed().toCaseFolded()].append(row["id"].toString());
    }
    for (auto &value : rows) {
        auto row = value.toMap();
        const auto name = row["name"].toString();
        const auto peers = ids.value(name.trimmed().toCaseFolded());
        auto label = name;
        if (peers.size() > 1) {
            const auto id = row["id"].toString();
            qsizetype width = 6;
            for (const auto &other : peers)
                while (width < id.size() && other != id && other.right(width) == id.right(width))
                    ++width;
            // Keep the distinguishing text visible even if a long name is elided.
            label = "[" + id.right(width) + "] " + name;
        }
        row["displayName"] = label;
        value = row;
    }
}

inline QString credentialKey(const QString &id) {
    return "connections/credentials/" + id;
}

inline bool sameBrokerAccount(const QJsonObject &first, const QJsonObject &second) {
    return first["host"].toString().compare(second["host"].toString(), Qt::CaseInsensitive) == 0 &&
           first["port"] == second["port"] && first["tls"] == second["tls"] &&
           first["username"] == second["username"];
}

inline QString validateBrokerPassword(const QString &password, bool clearPassword) {
    if (clearPassword && !password.isEmpty())
        return "Choose either a new MQTT password or Clear Saved Password.";
    if (password.size() > 4096)
        return "The MQTT password is too long.";
    if (password.contains(QChar::Null))
        return "Invalid MQTT password.";
    return {};
}

inline QString validate(const QJsonObject &value) {
    static const QRegularExpression identifier("^[a-f0-9]{32}$");
    const auto id = value["id"].toString();
    const auto name = value["name"].toString();
    if (!identifier.match(id).hasMatch() || name.trimmed().isEmpty() || name.size() > 80 ||
        name.contains(QRegularExpression("[\\x00-\\x1f]")))
        return "Enter an installation name of 1 to 80 characters.";
    if (!value["enabled"].isBool() || !value["controls"].isBool())
        return "Invalid installation permissions.";
    if (value.contains("allowLan") && !value["allowLan"].isBool())
        return "Invalid local pairing option.";
    if (!value["allowLan"].toBool(true) && value["url"].toString().trimmed().isEmpty())
        return "Enter the Home Assistant HTTPS address for cloud-only access.";
    if (value["type"] != "api" && value["type"] != "mqtt")
        return "Choose Home Assistant API or MQTT.";
    {
        if (!value["url"].isString())
            return "Enter a Home Assistant URL or leave it empty for local pairing.";
        const auto address = value["url"].toString();

        const QUrl url(address, QUrl::StrictMode);
        if (!address.isEmpty() && (address.size() > 2048 || !url.isValid() || url.scheme() != "https" ||
                                   url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() ||
                                   url.hasFragment() || (!url.path().isEmpty() && url.path() != "/")))
            return "Use the Home Assistant HTTPS address, without a path, query or embedded login.";
    }
    const auto mqtt = value["mqtt"].toObject();
    const auto host = mqtt["host"].toString();
    if (host.isEmpty() && value["type"] != "mqtt")
        return {};
    const int port = mqtt["port"].toInt();
    if (host.isEmpty() || host.size() > 253 || host.contains(QRegularExpression("[\\s/@?#\\x00]")) ||
        port < 1 || port > 65535 || mqtt["port"].toDouble() != port || !mqtt["tls"].isBool() ||
        (mqtt["scope"] != "local" && mqtt["scope"] != "cloud") ||
        (mqtt["scope"] == "cloud" && !mqtt["tls"].toBool()))
        return "Enter a broker hostname and port. Cloud connections require TLS.";
    for (const auto *key : {"username", "ca", "certificate", "key"})
        if (!mqtt[key].isString() || mqtt[key].toString().size() > 32767 ||
            mqtt[key].toString().contains(QChar(0)))
            return "Invalid MQTT username or certificate path.";
    if (mqtt["tls"].toBool() && mqtt["certificate"].toString().isEmpty() != mqtt["key"].toString().isEmpty())
        return "Provide both the MQTT client certificate and its private key.";
    return {};
}

inline QJsonObject sanitise(QJsonObject value) {
    QJsonObject result;
    for (const auto *key : {"id", "name", "type", "enabled", "controls", "url"})
        result[key] = value[key];
    // Omitted means the original behaviour, including for older backups.
    if (value.contains("allowLan") && value["allowLan"] != true) result["allowLan"] = value["allowLan"];
    QJsonObject mqtt;
    for (const auto *key : {"host", "port", "tls", "scope", "username", "ca", "certificate", "key"})
        if (value["mqtt"].toObject().contains(key))
            mqtt[key] = value["mqtt"].toObject()[key];
    result["mqtt"] = mqtt;
    return result;
}

inline QJsonArray portableInstallations(const QJsonArray &definitions) {
    QJsonArray result;
    for (const auto &value : definitions) {
        auto row = sanitise(value.toObject());
        auto mqtt = row["mqtt"].toObject();
        for (const auto key : {"ca", "certificate", "key"})
            if (mqtt.contains(key)) mqtt[key] = QString{};
        row["mqtt"] = mqtt;
        result.append(row);
    }
    return result;
}
} // namespace InstallationConfig
