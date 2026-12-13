#pragma once

#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>

// Resolved once per profile change and shared by the editor and both transports.
struct DeliveryRates {
    int normalMs;
    int highMs;
    int coreMs;
    int memoryMs;
    int storageMs;
    int maxWaitMs;

    static bool validPreset(const QString &name) {
        return name == "balanced" || name == "efficient" || name == "realtime" || name == "custom";
    }

    static DeliveryRates forPreset(const QString &name, int normal = 1000, int fast = 100) {
        if (name == "efficient")
            return {15000, 2000, 30000, 30000, 60000, 120000};
        if (name == "balanced")
            return {5000, 1000, 15000, 10000, 60000, 60000};
        if (name == "realtime")
            return {1000, 100, 1000, 1000, 1000, 60000};
        return {normal, fast, normal, normal, normal, 60000};
    }

    static bool automatic(const QString &name) { return name == "balanced" || name == "efficient"; }
};

struct SensorDelivery {
    int intervalMs = 0;
    double threshold = 0;
    int maxWaitMs = 0;

    static bool validOverrides(int interval, double change, int wait) {
        const auto validTime = [](int value) { return value == 0 || (value >= 50 && value <= 3600000); };
        return validTime(interval) && (wait == -1 || validTime(wait)) && std::isfinite(change) &&
               (change == -1 || (change >= 0 && change <= 1e12));
    }

    static SensorDelivery resolve(const QJsonObject &row, const QJsonObject &policy, const DeliveryRates &rates,
                                  bool automatic) {
        SensorDelivery rule{rates.normalMs, 0, rates.maxWaitMs};
        const auto id = row.value("id").toString();
        const auto source = row.value("source").toString();
        const bool fast = policy.value("high").toBool();
        const bool audioControl = id == "win_audio_volume" || id == "win_microphone_volume" ||
            id == "win_media_volume" || source == "beacn" || source == "voicemeeter";
        if (automatic && audioControl) {
            rule.intervalMs = 0;
        } else if (fast) {
            rule.intervalMs = rates.highMs;
        } else if (automatic) {
            const auto unit = row.value("unit").toString();
            const auto name = row.value("name").toString();
            const auto group = row.value("group").toString();
            const bool hardware = source == "hwinfo" || source == "coretemp" || source == "nvidia" ||
                                  source == "windows";
            // Match numbered cores/threads, including HWiNFO P-core 1 T0, but not
            // aggregate readings such as Core Max, GPU Core Load or CPU Package.
            static const QRegularExpression core(QStringLiteral(R"(\b(?:core|thread)\s*#?\s*\d+\b)"),
                                                  QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression memory(QStringLiteral(R"(\b(?:v?ram|memory)\b)"),
                                                    QRegularExpression::CaseInsensitiveOption);
            const bool perCore = hardware && (core.match(name).hasMatch() || core.match(group).hasMatch());
            if (perCore)
                rule.intervalMs = rates.coreMs;
            else if (id.startsWith("win_disk_") ||
                     (source == "hwinfo" && (name.contains("Drive Capacity", Qt::CaseInsensitive) ||
                                             name.contains("Drive Space", Qt::CaseInsensitive))))
                rule.intervalMs = rates.storageMs;
            else if (hardware && (group.startsWith("Memory /") || memory.match(name).hasMatch() ||
                                  id.startsWith("win_ram_")))
                rule.intervalMs = rates.memoryMs;

            if (hardware) {
                if (unit == QStringLiteral("°C")) rule.threshold = 0.5;
                else if (unit == QStringLiteral("°F")) rule.threshold = 0.9;
                else if (unit == "W") rule.threshold = 1;
                else if (unit.compare("RPM", Qt::CaseInsensitive) == 0 || unit == "MHz") rule.threshold = 50;
                else if (unit == "GHz") rule.threshold = 0.05;
                else if (unit == "%" && (source == "coretemp" || source == "nvidia" ||
                        group.contains("CPU", Qt::CaseInsensitive) || group.contains("GPU", Qt::CaseInsensitive) ||
                        name.contains("CPU", Qt::CaseInsensitive) || name.contains("GPU", Qt::CaseInsensitive) ||
                        perCore))
                    rule.threshold = 1;
            }
        }
        if (!fast && policy.value("intervalMs").toInt() > 0)
            rule.intervalMs = policy.value("intervalMs").toInt();
        if (policy.value("threshold").toDouble(-1) >= 0)
            rule.threshold = policy.value("threshold").toDouble();
        if (policy.value("maxWaitMs").toInt(-1) >= 0)
            rule.maxWaitMs = policy.value("maxWaitMs").toInt();
        if (rule.maxWaitMs)
            rule.maxWaitMs = qMax(rule.intervalMs, rule.maxWaitMs);
        return rule;
    }
};
