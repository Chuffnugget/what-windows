#include "app/UiMotion.h"
#include "ConfigurationFile.h"
#include "SettingsStore.h"
#include "comms/SensorDelivery.h"
#include "DesktopIconOptions.h"
#include "modules/desktop/DesktopArchive.h"
#include <QUuid>
#include "InstallationConfig.h"
#include "modules/haweb/WebOptions.h"
#include <QFile>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace ConfigurationFile {
namespace {
const QSet<QString> booleanKeys = {"start_minimised",
                                   "startup_notice",
                                   "ui/animations",
                                   "ui/window_animations",
                                   "ui/sidebar_collapsed",
                                   "updates/automatic",
                                   "updates/beta",
                                   "service_enabled",
                                   "remote/enabled",
                                   "browser/selected",
                                   "browser/unshared",
                                   "browser/favourites",
                                   "sources/hwinfo",
                                   "sources/session",
                                   "sources/wifi",
                                   "sources/auto_drives",
                                   "sources/foreground",
                                   "sources/window_titles",
                                   "sources/microphone",
                                   "sources/events",
                                   "sources/event_messages",
                                   "sources/media",
                                   "sources/media_titles",
                                   "sources/notifications",
                                   "sources/notification_contents",
                                   "sources/security",
                                   "sources/audio_activity",
                                   "sources/audio_levels",
                                   "sources/camera_usage",
                                   "sources/printers",
                                   "sources/windows_updates",
                                   "sources/update_restart",
                                   "sources/virtual_desktop",
                                   "sources/location",
                                   "sources/bluetooth",
                                   "sources/bluetooth_le",

                                   "modules/obs/enabled",
                                   "modules/network/enabled",
                                   "modules/coretemp/enabled",
                                   "modules/flux/enabled",
                                   "modules/flux/heartbeat",
                                   "modules/flux/extended",
                                   "modules/flux/local_control",
                                   "modules/flux/ha_control",
                                   "modules/flux/cloud_control",
                                   "modules/nvidia/enabled",
                                   "modules/haweb/enabled",
                                   "modules/desktop/enabled",
                                   "modules/desktop/open_on_start",
                                   "modules/desktop/windowed",
                                   "modules/icue/enabled",
                                   "modules/windows/enabled",
                                   "modules/icue/direct",
                                   "modules/icue/automation",
                                   "modules/icue/automationControl",
                                   "modules/icue/control",
                                   "modules/windows/displays",
                                   "modules/windows/ddc",
                                   "modules/windows/ddc_cloud",
                                   "modules/windows/lighting",
                                   "modules/windows/lighting_cloud",
                                   "modules/beacn/enabled",
                                   "modules/voicemeeter/enabled",
                                   "modules/voicemeeter/control",
                                   "modules/voicemeeter/cloud",
                                   "modules/beacn/control",
                                   "modules/beacn/cloud",
                                   "modules/wallpaper/enabled",
                                   "modules/wallpaper/control",
                                   "modules/wallpaper/share_path",
                                   "modules/wallpaper/cloud",
                                   "controls/what",
                                   "controls/media",
                                   "controls/power",
                                   "controls/power_plan",
                                   "controls/urls",
                                   "controls/monitor",
                                   "controls/shell",
                                   "controls/notifications",
                                   "controls/announcements",
                                   "controls/input",
                                   "controls/displays",
                                   "controls/ddc",
                                   "controls/dynamic_lighting"};
const QMap<QString, QPair<double, double>> ranges = {{"sources/audio_level_ms", {200, 2000}},{"sample_seconds", {0.5, 60}},
                                                     {"publish_seconds", {1, 300}},
                                                     {"port", {1024, 65535}},
                                                     {"hwinfo_check_ms", {100, 10000}},
                                                     {"publishingNormalMs", {100, 60000}},
                                                     {"publishingHighMs", {50, 60000}},
                                                     {"modules/obs/port", {1, 65535}},
                                                     {"modules/obs/poll_ms", {500, 60000}},
                                                     {"modules/network/poll_ms", {2000, 60000}},
                                                     {"modules/coretemp/poll_ms", {500, 60000}},
                                                     {"modules/flux/port", {1024, 65535}},
                                                     {"modules/nvidia/poll_ms", {500, 60000}},
                                                     {"modules/haweb/scale", {50, 200}},
                                                     {"ui/sidebar_width", {180, 360}},
                                                     {"ui/timing/hover", {0, 2000}},
                                                     {"ui/timing/controls", {0, 2000}},
                                                     {"ui/timing/panels", {0, 2000}},
                                                     {"ui/timing/lists", {0, 2000}},
                                                     {"ui/timing/pages", {0, 2000}},
                                                     {"ui/timing/titles", {0, 2000}},
                                                     {"ui/timing/dialogEnter", {0, 2000}},
                                                     {"ui/timing/dialogExit", {0, 2000}},
                                                     {"ui/timing/windowEnter", {0, 2000}},
                                                     {"ui/timing/windowExit", {0, 2000}},
                                                     {"ui/refraction_strength", {0, 150}},
                                                     {"ui/timing/logo", {250, 10000}},
                                                     {"ui/timing/logoPause", {0, 5000}},
                                                     {"ui/timing/toast", {500, 30000}}};

constexpr int maximumSensorIdLength = 512;

bool string(const QJsonValue &value, int maximum = 512) {
    return value.isString() && value.toString().size() <= maximum && !value.toString().contains(QChar(0));
}

bool number(const QJsonValue &value, double minimum, double maximum, bool integer = true) {
    return value.isDouble() && std::isfinite(value.toDouble()) && value.toDouble() >= minimum &&
           value.toDouble() <= maximum && (!integer || std::floor(value.toDouble()) == value.toDouble());
}

bool valid(const QString &key, const QJsonValue &value) {
    if (key == "publishingPreset")
        return DeliveryRates::validPreset(value.toString());
    if (key == "connections/default_installation") {
        static const QRegularExpression installationId("^[a-f0-9]{32}$");
        return value.isString() && installationId.match(value.toString()).hasMatch();
    }
    if (key == "desktop/profiles") return value.isObject() && DesktopArchive::valid(value.toObject());
    if (key == "connections/installations") {
        if (!value.isArray()) return false;
        QSet<QString> ids;
        for (const auto &entry : value.toArray()) {
            const auto row = entry.toObject();
            const auto id = row["id"].toString();
            if (ids.contains(id) || !InstallationConfig::validate(row).isEmpty() ||
                InstallationConfig::sanitise(row) != row) return false;
            ids.insert(id);
        }
        return true;
    }
    if (key == "modules/haweb/options")
        return value.isObject() && WebOptions::valid(value.toObject().toVariantMap());
    if (booleanKeys.contains(key))
        return value.isBool();
    if (ranges.contains(key))
        return number(value, ranges[key].first, ranges[key].second, key != "sample_seconds");
    if (key == "modules/haweb/mode")
        return value == "windowed" || value == "fullscreen" || value == "desktop" || value == "pip";
    if (key == "modules/haweb/hotkey" || key == "modules/desktop/hotkey")
        return value.isString() && WebOptions::validHotkey(value.toString());
    if (key == "modules/haweb/url") {
        if (!string(value, 2048)) return false;
        const QUrl url(value.toString(), QUrl::StrictMode);
        return value.toString().isEmpty() || (url.isValid() && !url.host().isEmpty()
            && url.userInfo().isEmpty() && (url.scheme() == "http" || url.scheme() == "https"));
    }
    if (key == "ui/theme")
        return value.isString() && QStringList{"blue", "dark-grey", "slate", "forest", "plum"}.contains(value.toString());
    if (key == "ui/transition_style")
        return value.isString() && UiMotion::find(value.toString());
    if (key == "ui/window_mode")
        return value.isString() && QStringList{"normal", "maximised", "fullscreen"}.contains(value.toString());
    if (key == "license")
        return value.isString() && QStringList{"unknown", "free", "pro"}.contains(value.toString());
    if (key == "browser/source" || key == "browser/query")
        return string(value, 256);
    if (key == "remote/url") {
        if (!string(value, 2048))
            return false;
        if (value.toString().isEmpty())
            return true;
        const QUrl url(value.toString(), QUrl::StrictMode);
        return url.isValid() && url.scheme() == "https" && !url.host().isEmpty() &&
               url.userInfo().isEmpty() && !url.hasQuery() && !url.hasFragment() &&
               (url.path().isEmpty() || url.path() == "/");
    }
    if (key == "colours/recent" || key == "colours/favourites") {
        const int limit = key == "colours/recent" ? 16 : 32;
        if (!value.isArray() || value.toArray().size() > limit)
            return false;
        static const QRegularExpression colour("^#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$");
        for (const auto &entry : value.toArray())
            if (!entry.isString() || !colour.match(entry.toString()).hasMatch())
                return false;
        return true;
    }
    if (key == "ui/module_order") {
        if (!value.isArray() || value.toArray().size() > 64)
            return false;
        for (const auto &entry : value.toArray())
            if (!string(entry, 64))
                return false;
        return true;
    }
    if (key == "selected" || key == "favourites" || key == "collapsed") {
        if (!value.isArray())
            return false;
        for (auto entry : value.toArray())
            if (!string(entry, maximumSensorIdLength))
                return false;
        return true;
    }
    constexpr auto prefix = QLatin1StringView("publishing/");
    if (key.startsWith(prefix) && key.size() > prefix.size() &&
        key.size() <= prefix.size() + maximumSensorIdLength) {
        const auto policy = value.toObject();
        const int extras = policy.contains("intervalMs") + policy.contains("threshold") + policy.contains("maxWaitMs");
        return value.isObject() && policy.size() == 3 + extras && number(policy["scope"], 0, 3) &&
               policy["high"].isBool() && number(policy["decimals"], -1, 6) &&
               (!policy.contains("intervalMs") || number(policy["intervalMs"], 50, 3600000)) &&
               (!policy.contains("threshold") || number(policy["threshold"], 0, 1e12, false)) &&
               (!policy.contains("maxWaitMs") || policy["maxWaitMs"] == QJsonValue(0) ||
                number(policy["maxWaitMs"], 50, 3600000));
    }
    if (key == "mqtt/options") {
        if (!value.isObject())
            return false;
        const auto object = value.toObject();
        if (object.size() != 5)
            return false;
        const auto host = object["host"].toString();
        return string(object["host"], 253) && !host.isEmpty() &&
               !host.contains(QRegularExpression("[\\s/@?#]")) && number(object["port"], 1, 65535) &&
               object["tls"].isBool() && string(object["username"], 1024) &&
               (object["scope"] == "local" || (object["scope"] == "cloud" && object["tls"].toBool()));
    }
    if (key == "tray/sensors" || key == "taskbar/icons" || key == "tray/main") {
        const bool primary = key == "tray/main";
        if (primary ? !value.isObject() : !value.isArray()) return false;
        const auto entries = primary ? QJsonArray{value} : value.toArray();
        if (entries.size() > (key == "tray/sensors" ? 64 : 33)) return false;
        QSet<QString> ids;
        const QSet<QString> allowed{"id", "name", "source", "foreground", "background", "font",
                                    "sensor", "image", "target", "action", "symbol"};
        for (const auto &entry : entries) {
            if (!entry.isObject()) return false;
            const auto row = entry.toObject();
            for (auto it = row.begin(); it != row.end(); ++it)
                if (!allowed.contains(it.key())) return false;
            const auto id = row["id"].toString();
            if (!string(row["id"], key == "taskbar/icons" ? 80 : 512) || id.isEmpty() || ids.contains(id) ||
                (primary && id != "main") || (key == "tray/sensors" && id == "main") ||
                !string(row["name"], 255) || !string(row["foreground"], 32) ||
                !string(row["background"], 32) || !string(row["font"], 512)) return false;
            ids.insert(id);
            if ((row.contains("source") && !string(row["source"], 64)) ||
                (row.contains("sensor") && !string(row["sensor"], 512)) ||
                (row.contains("image") && !string(row["image"], 1024 * 1024))) return false;
            const bool desktop = row["target"] == "desktop";
            if (row.contains("target") && (!desktop || id == "main")) return false;
            if (row.contains("action") && (!desktop || !DesktopIconOptions::validAction(row["action"].toString()))) return false;
            if (row.contains("symbol") && row["symbol"] != "" && (!desktop || row["symbol"] != "grid")) return false;
        }
        return true;
    }
    return false;
}

QByteArray scalar(const QJsonValue &value) {
    const auto array = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return array.mid(1, array.size() - 2);
}
} // namespace

bool permission(const QString &key) {
    return key.startsWith("controls/") || key.startsWith("sources/") || key.startsWith("modules/") ||
           key.startsWith("publishing/") || key == "selected" || key == "remote/enabled" ||
           key == "service_enabled" || key == "connections/installations";
}

// A selected reading without a policy is Local on the source PC. Carry that
// meaning through a merge, even when the destination has an old Cloud policy.
static void completeSelectionPolicies(QJsonObject &values) {
    const QJsonObject local{{"scope", 1}, {"high", false}, {"decimals", -1}};
    for (const auto &id : values.value("selected").toArray()) {
        const auto key = "publishing/" + id.toString();
        if (!values.contains(key) && valid(key, local))
            values.insert(key, local);
    }
}

static QJsonObject snapshotForDesktop(QSettings &settings, const QString &desktopPath, QString &error,
                                      bool keepExistingDesktop = false) {
    error.clear();
    settings.sync();
    QJsonObject values;
    for (const auto &key : settings.allKeys()) {
        // Allowlist before reading: never serialize identities, tokens, private keys or sensor caches.
        if (!booleanKeys.contains(key) && !ranges.contains(key) && key != "license" && key != "publishingPreset" &&
            key != "modules/desktop/hotkey" && key != "modules/haweb/url" && key != "modules/haweb/mode" &&
            key != "modules/haweb/hotkey" && key != "modules/haweb/options" &&
            key != "ui/window_mode" && key != "ui/theme" && key != "ui/transition_style" && key != "ui/module_order" && key != "browser/source" &&
            key != "remote/url" && key != "selected" && key != "favourites" && key != "colours/recent" &&
            key != "colours/favourites" && key != "mqtt/options" && key != "tray/sensors" && key != "tray/main" && key != "taskbar/icons" &&
            key != "connections/installations" && key != "connections/default_installation" && !key.startsWith("publishing/"))
            continue;
        auto value = QJsonValue::fromVariant(settings.value(key));
        if (booleanKeys.contains(key))
            value = settings.value(key).toBool();
        if (ranges.contains(key))
            value = settings.value(key).toDouble();
        // Older bulk edits stored only the flags they changed.
        if (key.startsWith("publishing/") && value.isObject()) {
            auto policy = value.toObject();
            if (!policy.contains("scope")) policy["scope"] = 1;
            if (!policy.contains("high")) policy["high"] = false;
            if (!policy.contains("decimals")) policy["decimals"] = -1;
            value = policy;
        }
        if (key == "selected" || key == "favourites" || key == "colours/recent" ||
            key == "colours/favourites" || key == "ui/module_order")
            value = QJsonArray::fromStringList(settings.value(key).toStringList());
        if (key == "tray/sensors" || key == "taskbar/icons")
            value = QJsonDocument::fromJson(settings.value(key).toByteArray()).array();
        if (key == "tray/main")
            value = QJsonDocument::fromJson(settings.value(key).toByteArray()).object();
        if (key == "connections/installations")
            value = InstallationConfig::portableInstallations(value.toArray());
        if (key == "mqtt/options") {
            const auto original = value.toObject();
            QJsonObject safe;
            for (const auto field : {"host", "port", "tls", "scope", "username"})
                safe[field] = original[field];
            value = safe;
        }
        if (valid(key, value))
            values[key] = value;
    }
    completeSelectionPolicies(values);
    const auto desktop = DesktopArchive::capture(desktopPath, error);
    // Include readable, retained profiles in the merged size check. A broken
    // existing profile must not block an unrelated settings-only import.
    if (keepExistingDesktop && !error.isEmpty()) {
        error.clear();
        return values;
    }
    if (!error.isEmpty()) return {};
    if (!desktop.isEmpty()) values["desktop/profiles"] = desktop;
    return values;
}

QJsonObject snapshot(QSettings &settings, QString *error) {
    QString message;
    const auto values = snapshotForDesktop(settings, QFileInfo(settings.fileName()).absolutePath() + "/desktop", message);
    if (error) *error = message;
    return values;
}

QByteArray encode(const QJsonObject &values) {
    QByteArray data =
        "# WHAT configuration - YAML 1.2 (JSON flow values)\n# No passwords, pairing identity or private "
        "keys. Review before sharing.\nformat: \"WHAT configuration\"\nversion: 1\nsettings:\n";
    for (auto it = values.begin(); it != values.end(); ++it)
        data += "  " + scalar(it.key()) + ": " + scalar(it.value()) + "\n";
    return data;
}

Result decode(const QByteArray &data) {
    Result result;
    auto fail = [&](const QString &message) { return Result{{}, message}; };
    if (data.size() > maximumBytes)
        return fail("Configuration is larger than 32 MiB.");
    bool format = false, version = false, settings = false;
    const QRegularExpression entry(R"yaml(^  ("(?:[^"\\]|\\.)*"):\s*(.+)$)yaml");
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8(data);
    if (utf8.hasError())
        return fail("Configuration must use valid UTF-8 text.");
    int lineNumber = 0;
    for (auto line : text.split('\n')) {
        ++lineNumber;
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.trimmed().isEmpty() || line.trimmed().startsWith('#'))
            continue;
        if (!format && line == "format: \"WHAT configuration\"") {
            format = true;
            continue;
        }
        if (format && !version && line == "version: 1") {
            version = true;
            continue;
        }
        if (version && !settings && line == "settings:") {
            settings = true;
            continue;
        }
        const auto match = entry.match(line);
        if (!settings || !match.hasMatch())
            return fail(QString("Unsupported YAML or schema at line %1. Use a WHAT-exported configuration.")
                            .arg(lineNumber));
        QJsonParseError error;
        const auto keyArray =
            QJsonDocument::fromJson(("[" + match.captured(1) + "]").toUtf8(), &error).array();
        if (error.error != QJsonParseError::NoError || keyArray.size() != 1 || !keyArray[0].isString())
            return fail("Invalid setting name.");
        const auto key = keyArray[0].toString();
        const auto valueArray =
            QJsonDocument::fromJson(("[" + match.captured(2) + "]").toUtf8(), &error).array();
        // Discard retired UI preferences without rejecting an otherwise valid backup.
        if (key == "hide_connection" && error.error == QJsonParseError::NoError &&
            valueArray.size() == 1 && valueArray[0].isBool())
            continue;
        if (key == "ui/timing/tooltips" && error.error == QJsonParseError::NoError &&
            valueArray.size() == 1 && valueArray[0].isDouble() &&
            valueArray[0].toDouble() >= 0 && valueArray[0].toDouble() <= 2000)
            continue;
        if (error.error != QJsonParseError::NoError || valueArray.size() != 1 || !valid(key, valueArray[0]) ||
            result.values.contains(key))
            return fail(QString("Invalid, duplicate or unsupported setting at line %1: %2")
                            .arg(lineNumber)
                            .arg(key.left(100)));
        // Redact local paths and document links from old backups before the
        // import preview, the pending file and the eventual restore.
        if (key == "connections/installations")
            result.values[key] = InstallationConfig::portableInstallations(valueArray[0].toArray());
        else if (key == "desktop/profiles")
            result.values[key] = DesktopArchive::withoutDocumentLinks(valueArray[0].toObject());
        else
            result.values[key] = valueArray[0];
    }
    if (!settings || result.values.isEmpty())
        return fail("No supported configuration settings found.");
    completeSelectionPolicies(result.values); // Older backups omitted defaults.
    return result;
}

Result read(const QString &path) {
    QFile file(path);
    QByteArray data;
    const auto error = readComplete(file, data);
    if (!error.isEmpty())
        return {{}, error};
    auto result = decode(data);
    if (result.error.isEmpty()) {
        result.preview = QString::fromUtf8(data.left(64 * 1024));
        if (data.size() > 64 * 1024)
            result.preview += "\n\n[Preview limited to 64 KiB. Review the full YAML file in a text editor "
                              "before importing.]";
    }
    return result;
}

QString write(const QString &path, const QByteArray &data) {
    const auto result = decode(data);
    if (!result.error.isEmpty())
        return result.error;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return file.errorString();
    return {};
}

QString applyPending(QSettings &settings) {
    const auto pending = settings.fileName() + ".import.yaml";
    if (!QFile::exists(pending))
        return {};
    const auto result = read(pending);
    if (!result.error.isEmpty())
        return "Configuration import rejected: " + result.error;
    // Prepare a complete merged YAML separately, then replace atomically. Keep a private local rollback copy.
    settings.sync();
    if (settings.status() != QSettings::NoError)
        return "Could not read the current configuration.";
    QTemporaryDir temporary(QFileInfo(settings.fileName()).absolutePath() + "/config-import-XXXXXX");
    if (!temporary.isValid())
        return temporary.errorString();
    const auto temporaryPath = temporary.filePath("settings.yaml");
    {
        QSettings merged(temporaryPath, settings.format());
        for (const auto &key : settings.allKeys())
            merged.setValue(key, settings.value(key));
        for (auto it = result.values.begin(); it != result.values.end(); ++it) {
            if (it.key() == "collapsed" || it.key() == "browser/query" || it.key() == "desktop/profiles" ||
                it.key() == "connections/default_installation")
                continue;
            if (it.key() == "tray/main")
                merged.setValue(it.key(), QJsonDocument(it.value().toObject()).toJson(QJsonDocument::Compact));
            else if (it.key() == "tray/sensors" || it.key() == "taskbar/icons")
                merged.setValue(it.key(), QJsonDocument(it.value().toArray()).toJson(QJsonDocument::Compact));
            else if (it.key() == "selected" || it.key() == "favourites") {
                QStringList ids;
                for (auto id : it.value().toArray())
                    ids << id.toString();
                merged.setValue(it.key(), ids);
            } else
                merged.setValue(it.key(), it.value().toVariant());
        }
        if (result.values.contains("connections/installations")) {
            auto entries = merged.value("connections/installations").toList();
            QSet<QString> importedIds;
            for (auto &entry : entries) {
                auto row = entry.toMap();
                importedIds.insert(row.value("id").toString());
                row["enabled"] = false;
                entry = row;
            }
            merged.setValue("connections/installations", entries);
            // Only matching local pairing identities survive replacement. Broker
            // passwords need explicit re-entry even if the imported ID matches.
            merged.beginGroup("connections/credentials");
            for (const auto &id : merged.childKeys()) {
                if (!importedIds.contains(id)) {
                    merged.remove(id);
                    continue;
                }
                auto credentials = merged.value(id).toMap();
                credentials.remove("password");
                merged.setValue(id, credentials);
            }
            merged.endGroup();
        }
        const QString defaultKey = QStringLiteral("connections/default_installation");
        const QString homesKey = QStringLiteral("connections/installations");
        if (result.values.contains(defaultKey) || result.values.contains(homesKey)) {
            const auto homes = merged.value(homesKey).toList();
            const auto includes = [&homes](const QString &id) {
                return !id.isEmpty() && std::any_of(homes.cbegin(), homes.cend(), [&id](const QVariant &home) {
                    return home.toMap().value("id").toString() == id;
                });
            };
            const auto preferred = result.values.value(defaultKey).toString();
            if (includes(preferred))
                merged.setValue(defaultKey, preferred);
            else if (result.values.contains(homesKey) &&
                     (preferred.isEmpty() || !includes(merged.value(defaultKey).toString())))
                merged.remove(defaultKey); // Older full backups default to their first home.
        }
        if (result.values.contains("selected"))
            merged.setValue("sensor_selection_restored", true);
        if (result.values.contains("remote/enabled"))
            merged.setValue("remote/enabled", false);
        if (result.values.contains("remote/url")) {
            QUrl url(result.values["remote/url"].toString());
            url.setScheme("wss");
            url.setPath("/api/what/connect");
            merged.setValue("remote/endpoint", url.toString());
            // New destinations must be explicitly enabled after review on this PC.
            merged.setValue("remote/enabled", false);
        }
        if (result.values.contains("mqtt/options")) {
            merged.remove("mqtt/password");
            merged.setValue("mqtt/preferred", false);
            merged.setValue("mqtt/paused", true);
        }
        if (result.values.contains("publishingPreset") && result.values["publishingPreset"] != "custom") {
            const auto rates = DeliveryRates::forPreset(result.values["publishingPreset"].toString());
            merged.setValue("publishingNormalMs", rates.normalMs);
            merged.setValue("publishingHighMs", rates.highMs);
        } else if (!result.values.contains("publishingPreset") &&
                   (result.values.contains("publishingHighMs") || result.values.contains("publishingNormalMs"))) {
            merged.setValue("publishingPreset", "custom");
        }
        if (merged.value("publishingHighMs", 100).toInt() > merged.value("publishingNormalMs", 1000).toInt())
            merged.setValue("publishingHighMs", merged.value("publishingNormalMs", 1000));
        merged.sync();
        if (merged.status() != QSettings::NoError)
            return "Could not prepare imported settings.";
        // A Desktop-only import on the first launch leaves QSettings clean,
        // so sync() can legitimately have nothing to write to the new file.
        if (merged.format() == SettingsStore::format() && merged.allKeys().isEmpty()
            && !QFileInfo::exists(temporaryPath)) {
            QSaveFile empty(temporaryPath);
            if (!empty.open(QIODevice::WriteOnly) || !SettingsStore::writeEmptySettings(empty) || !empty.commit())
                return "Could not prepare the empty settings profile.";
        }
    }
    const auto desktopPath = QFileInfo(settings.fileName()).absolutePath() + "/desktop";
    const auto stagedDesktop = temporary.filePath("desktop");
    const bool restoreDesktop = result.values.contains("desktop/profiles");
    if (restoreDesktop) {
        if (QFileInfo(desktopPath).isSymbolicLink() || QFileInfo(desktopPath).isJunction())
            return "Desktop import refused: its destination is a linked directory.";
        const auto error = DesktopArchive::prepare(stagedDesktop, result.values["desktop/profiles"].toObject());
        if (!error.isEmpty()) return error;
    }
    {
        QSettings staged(temporaryPath, settings.format());
        QString error;
        const auto portable = snapshotForDesktop(staged, restoreDesktop ? stagedDesktop : desktopPath, error,
                                                 !restoreDesktop);
        if (error.isEmpty() && encode(portable).size() > maximumBytes)
            error = "Configuration is larger than 32 MiB.";
        if (!error.isEmpty())
            return "Configuration import rejected: " + error;
    }
    // Local settings may include caches larger than the portable export budget.
    // Verify both inputs before committing a backup or swapping Desktop folders.
    QFile replacement(temporaryPath);
    QByteArray bytes;
    if (const auto error = readComplete(replacement, bytes, QByteArray::maxSize()); !error.isEmpty())
        return error;
    replacement.close();
    if (bytes.isEmpty())
        return "The prepared configuration is empty.";
    QFile original(settings.fileName());
    if (original.exists()) {
        QByteArray currentBytes;
        if (const auto error = readComplete(original, currentBytes, QByteArray::maxSize()); !error.isEmpty())
            return error;
        QSaveFile backup(settings.fileName() + ".before-import");
        if (!backup.open(QIODevice::WriteOnly) || backup.write(currentBytes) != currentBytes.size() ||
            !backup.commit())
            return "Could not back up current settings: " + backup.errorString();
        original.close();
    }
    // Keep the previous Desktop directory alongside the settings rollback copy.
    // Only fixed, locally derived paths participate in this transaction.
    const auto desktopBackup = desktopPath + ".before-import-" + QUuid::createUuid().toString(QUuid::Id128);
    bool movedDesktop = false;
    if (restoreDesktop) {
        movedDesktop = QFileInfo::exists(desktopPath);
        if (movedDesktop && !QDir().rename(desktopPath, desktopBackup))
            return "Could not back up Desktop profiles; nothing was imported.";
        if (!QDir().rename(stagedDesktop, desktopPath)) {
            if (movedDesktop) QDir().rename(desktopBackup, desktopPath);
            return "Could not restore Desktop profiles; nothing was imported.";
        }
    }
    QSaveFile destination(settings.fileName());
    if (!destination.open(QIODevice::WriteOnly) || destination.write(bytes) != bytes.size() ||
        !destination.commit()) {
        if (restoreDesktop) {
            QDir().rename(desktopPath, stagedDesktop);
            if (movedDesktop) QDir().rename(desktopBackup, desktopPath);
        }
        return destination.errorString();
    }
    settings.sync();
    if (!QFile::remove(pending))
        return "Configuration imported, but its pending file could not be removed.";
    return "Configuration imported. Connection credentials may need re-entering.";
}
} // namespace ConfigurationFile
