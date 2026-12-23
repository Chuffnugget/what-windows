#pragma once
#include "SensorDelivery.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QHash>
#include <QSet>
#include <cmath>

// Each transport peer owns a cache: scope changes never reuse another peer's values.
class PublishingPolicy {
    struct Reading {
        QJsonObject sent, policy;
        QJsonValue observed;
        qint64 sentAt = 0;
        SensorDelivery rule;
    };
    QHash<QString, Reading> values;
    int suppressed = 0;
    int wake = 0;
    QString lastPreset;
    int lastNormal = 0, lastFast = 0;

    static bool isTransportCapability(const QString &id) {
        return id == "win_media_can_play" || id == "win_media_can_pause" ||
               id == "win_media_can_stop" || id == "win_media_can_next" ||
               id == "win_media_can_previous" || id == "win_media_can_seek" ||
               id == "win_media_can_shuffle" || id == "win_media_can_repeat";
    }

    // The WHAT group also contains status readings owned by other modules.
    // Check the same switch as the module payload before caching any value.
    static bool cloudAllowed(const QJsonObject &frame, const QJsonObject &row, const QString &id) {
        const auto source = row.value("source");
        if (source == "beacn" || id == "app_beacn_connected")
            return frame.value("beacn").toObject().value("cloud").toBool();
        if (source == "voicemeeter" || id == "app_voicemeeter_connected")
            return frame.value("voicemeeter").toObject().value("cloud").toBool();
        if (source == "wallpaper" || id == "app_wallpaper_running" || id == "app_wallpaper_installed")
            return frame.value("wallpaper").toObject().value("cloud").toBool();
        if (source == "custom" || id == "app_custom_enabled")
            return frame.value("custom").toObject().value("cloud").toBool();
        return true;
    }

public:
    static constexpr qsizetype maximumWireReadings = 10000;

    void reset() {
        values.clear();
        wake = suppressed = 0;
    }

    int suppressedChanges() const { return suppressed; }

    int nextWake() const {
        return wake;
    }

    QJsonObject apply(QJsonObject frame, bool cloud, qint64 now, bool event = false,
                      const QString &session = {}) {
        wake = suppressed = 0;
        const auto cleanupSession = frame.take("_cleanup_session").toString();
        if (!cleanupSession.isEmpty() && cleanupSession != session)
            frame.remove("entity_cleanup");
        if (cloud) {
            frame.remove("selected_sensor_ids");
            frame.remove("entity_cleanup");
        }
        const auto policies = frame.take("_publishing").toObject();
        const int defaultScope = frame.take("_default_scope").toInt(3);
        const auto eventIds = frame.take("_event_ids").toArray();
        frame.remove("_event_scopes"); // Also strip it on a mailbox overflow baseline.
        frame.remove("_reading_event_scopes");
        const int normal = qBound(100, frame.take("_normal_ms").toInt(1000), 60000);
        const int fast = qBound(50, frame.take("_fast_ms").toInt(100), normal);
        const auto preset = frame.take("_delivery_preset").toString();
        const auto rates = DeliveryRates::forPreset(preset, normal, fast);
        const bool automatic = DeliveryRates::automatic(preset);
        const bool ratesChanged = preset != lastPreset || normal != lastNormal || fast != lastFast;
        lastPreset = preset;
        lastNormal = normal;
        lastFast = fast;
        QJsonArray rows;
        QSet<QString> present;
        for (auto value : frame["sensors"].toArray()) {
            // Snapshot rows have stable order. Count only rows admitted for this peer's scope.
            if (rows.size() == maximumWireReadings)
                break;
            auto row = value.toObject();
            const auto id = row["id"].toString();
            if (cloud && !cloudAllowed(frame, row, id))
                continue;
            const auto policy = policies[id].toObject();
            const int mask = policy["scope"].toInt(defaultScope);
            if (!(mask & (cloud ? 2 : 1)))
                continue;
            present.insert(id);
            if (row["kind"] == "number" && row["value"].isDouble()) {
                const int digits = row.value("unit") == "%" ? 2 : policy["decimals"].toInt(-1);
                if (digits >= 0 && digits <= 6) {
                    const double scale = std::pow(10.0, digits);
                    const auto number = row["value"].toDouble();
                    if (std::isfinite(number * scale))
                        row["value"] = std::round(number * scale) / scale;
                }
            }
            auto &entry = values[id];
            const auto &last = entry.sent;
            const auto valueNow = row.value("value");
            // Classifying a core/thread or volume by its label is only necessary
            // on discovery or a configuration/metadata change, never per tick.
            const bool identityChanged = last.isEmpty() || last.value("unit") != row.value("unit") ||
                last.value("kind") != row.value("kind") || last.value("source") != row.value("source") ||
                last.value("name") != row.value("name") || last.value("group") != row.value("group");
            if (identityChanged || ratesChanged || policy != entry.policy) {
                entry.rule = SensorDelivery::resolve(row, policy, rates, automatic);
                entry.policy = policy;
            }
            if (last != row) {
                const auto &rule = entry.rule;
                const auto previous = last.value("value");
                const bool immediate = identityChanged || (event && eventIds.contains(id)) ||
                    row.value("available") != last.value("available") || row.value("kind") != "number" ||
                    !valueNow.isDouble() || !previous.isDouble() || previous == valueNow;
                const qint64 elapsed = now - entry.sentAt;
                const auto delta = std::abs(valueNow.toDouble() - previous.toDouble());
                // Compare to the last transmitted value. Small steps accumulate,
                // while a return to that baseline cancels the pending change.
                const bool belowThreshold = delta < rule.threshold && !qFuzzyCompare(delta, rule.threshold);
                const int deadline = belowThreshold ? rule.maxWaitMs : rule.intervalMs;
                if (immediate || ((!belowThreshold || deadline > 0) && elapsed >= deadline)) {
                    entry.sent = row;
                    entry.sentAt = now;
                } else {
                    if (entry.observed != valueNow)
                        ++suppressed;
                    // No periodic wake for a deadband with no maximum wait.
                    if (deadline > elapsed && (!wake || deadline - elapsed < wake))
                        wake = int(deadline - elapsed);
                }
            }
            entry.observed = valueNow;
            rows.append(entry.sent);
        }
        if (present.size() != values.size())
            values.removeIf([&](auto it) { return !present.contains(it.key()); });
        // Controls can supply the panel without a separate sensor entity. An unset
        // route defaults to Local, and a saved route also applies to the control copy.
        auto controls = frame["controls"].toObject(), controlValues = controls["values"].toObject();
        const bool mediaAllowed = controls.value("permissions").toObject().value("media").toBool();
        for (const auto &id : controlValues.keys()) {
            const auto policy = policies[id].toObject();
            if (!(policy["scope"].toInt(1) & (cloud ? 2 : 1))) {
                controlValues.remove(id);
                continue;
            }
            if (id.startsWith("win_media_can_")) {
                // Use the current session's boolean, never a cached sensor value.
                if (!mediaAllowed || !isTransportCapability(id) || !controlValues.value(id).isBool())
                    controlValues.remove(id);
                continue;
            }
            if (values.contains(id))
                controlValues[id] = values[id].sent.value("value");
            else if (id == "win_audio_volume" && controlValues[id].isDouble())
                controlValues[id] = std::round(controlValues[id].toDouble() * 100) / 100;
        }
        if (frame.contains("controls")) {
            controls["values"] = controlValues;
            frame["controls"] = controls;
        }
        if (frame.contains("flux")) {
            auto flux = frame.value("flux").toObject();
            const bool allowCloud = flux.take("cloud").toBool();
            if (cloud && !allowCloud) {
                flux["control_enabled"] = false;
                flux["actions"] = QJsonArray{};
            }
            frame["flux"] = flux;
        }
        auto displays = frame.value("displays").toObject();
        if (displays.contains("ddc_enabled")) {
            const bool allowCloud = displays.take("ddc_cloud").toBool();
            const bool remote = displays.value("ddc_control_enabled").toBool() && (!cloud || allowCloud);
            if (!remote) {
                displays["ddc_control_enabled"] = false;
                displays["ddc_busy"] = false;
                auto monitors = displays.value("monitors").toArray();
                for (qsizetype i = 0; i < monitors.size(); ++i) {
                    auto row = monitors.at(i).toObject();
                    row.remove("ddc");
                    monitors[i] = row;
                }
                displays["monitors"] = monitors;
            }
            frame["displays"] = displays;
        }
        auto lighting = frame["dynamic_lighting"].toObject();
        if (cloud && !lighting["cloud"].toBool())
            frame["dynamic_lighting"] = QJsonObject{
                {"enabled", false}, {"control_enabled", false}, {"cloud", false}, {"devices", QJsonArray{}}};
        if (cloud && frame.contains("voicemeeter") && !frame["voicemeeter"].toObject()["cloud"].toBool())
            frame["voicemeeter"] = QJsonObject{{"enabled", false}, {"connected", false}, {"cloud", false}, {"control_enabled", false}};
        if (cloud && !frame["beacn"].toObject()["cloud"].toBool())
            frame["beacn"] = QJsonObject{
                {"enabled", false}, {"connected", false}, {"ready", false}, {"control_enabled", false}};
        auto wallpaper = frame["wallpaper"].toObject();
        auto custom = frame["custom"].toObject();
        const auto cloudActions = custom.take("_cloud_actions").toArray();
        if (cloud) {
            QJsonArray actions;
            for (auto value : custom["actions"].toArray())
                if (cloudActions.contains(value.toObject()["id"]))
                    actions.append(value);
            custom["actions"] = actions;
        }
        if (frame.contains("custom"))
            frame["custom"] = custom;
        if (cloud && !frame["custom"].toObject()["cloud"].toBool())
            frame["custom"] = QJsonObject{{"enabled", false}, {"control_enabled", false},
                                          {"cloud", false}, {"actions", QJsonArray{}}};
        if (cloud && !wallpaper["cloud"].toBool())
            frame["wallpaper"] =
                QJsonObject{{"enabled", false}, {"running", false}, {"control_enabled", false}};
        frame["sensors"] = rows;
        return frame;
    }
};
