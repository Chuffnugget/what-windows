#include "Controller.h"
#include "Architecture.h"
#include "SensorPresentation.h"
#include "SoftwareVersions.h"
#include "modules/beacn/InstalledFiles.h"
#include <QtConcurrent>
#include <algorithm>
#include <utility>

void Controller::discoverWizardModules() {
    if (wizardScanning) return;
    wizardScanning = true;
    emit wizardDiscoveryChanged();
    QtConcurrent::run([fixture = testMode] {
        if (fixture) return QVariantMap{};
        auto modules = SoftwareVersions::wizardModules();
        if (Architecture::moduleAvailable("beacn")) {
            // Read installation metadata before the module is switched on.
            // The detected paths are placeholders, not persistent overrides.
            const auto files = discoverInstalledFiles({}, {}, true);
            auto beacn = modules.value("beacn").toMap();
            if (!files.value("appVersion").toString().isEmpty()) {
                beacn["installed"] = true;
                beacn["version"] = files.value("appVersion");
                beacn["appPath"] = files.value("appPath");
                beacn["audioMode"] = files.value("audioMode");
            }
            if (!files.value("driverVersion").toString().isEmpty()) {
                beacn["driverVersion"] = files.value("driverVersion");
                beacn["driverPath"] = files.value("driverPath");
            }
            modules["beacn"] = beacn;
        }
        return modules;
    }).then(this, [this](QVariantMap modules) {
        wizardDiscovery = std::move(modules);
        wizardScanning = false;
        emit wizardDiscoveryChanged();
    });
}

// Tens group interchangeable readings. Prefer a whole-device value over a
// hotspot, a per-core reading or an imitation such as "CPU Package Power Limit".
int Controller::hardwareSuggestion(const QString &name, const QString &unit) {
    const auto label = name.simplified().toLower();
    // HWiNFO accepts custom display labels. A renamed clock or voltage
    // must not displace a real temperature or utilisation reading.
    const auto symbol = unit.trimmed();
    if (symbol.isEmpty() || SensorPresentation::temperatureUnit(symbol)) {
        if (label == "cpu package" || label == "cpu package temperature") return 0;
        if (label == "cpu (tctl/tdie)" || label == "cpu die (average)") return 1;
        if (label == "core max" || label == "core temperatures") return 2;
        if (label == "gpu temperature") return 20;
        if (label == "gpu hot spot temperature" || label == "gpu hot spot") return 21;
    }
    if (symbol.isEmpty() || symbol == "%") {
        if (label == "total cpu usage") return 10;
        if (label == "total cpu utility") return 11;
        if (label == "gpu core load") return 30;
        if (label == "gpu utilization" || label == "gpu utilisation") return 31;
        if (label == "physical memory load") return 40;
    }
    if (label == "ram usage") return 40;
    if (label == "physical memory used") return 41;
    if (label == "gpu memory usage" && symbol == "%") return 50;
    if (label == "gpu memory allocated") return 51;
    if (label == "cpu package" && symbol == "W") return 60;
    if (label == "cpu package power") return 60;
    if (label == "gpu power") return 70;
    return -1;
}

namespace {
// Do not recommend identifying data such as network addresses, foreground
// windows, custom text, scene names, executable paths or any remote controls.
int suggestion(const QString &source, const QString &id, const QVariantMap &row) {
    static const QHash<QString, QStringList> ids{
        {"windows", {"win_ram_load", "win_uptime", "win_battery_level", "win_ac_power",
                     "win_opt_windows_updates_reboot"}},
        {"network", {"network_internet", "network_link", "network_ping_ms", "network_dns_ms"}},
        {"obs", {"obs_connected", "obs_stream_active", "obs_record_active", "obs_fps", "obs_render_skipped"}},
        {"beacn", {"beacn_ready", "beacn_sample_rate", "beacn_page", "beacn_dimmed"}},
        {"flux", {"flux_colour_temperature", "flux_relative_brightness"}},
        {"voicemeeter", {"voicemeeter_bus_0_gain", "voicemeeter_bus_0_mute",
                         "voicemeeter_strip_0_mute", "voicemeeter_bus_0_level"}}
    };
    if (source == "beacn" && id.startsWith("beacn_endpoint_")) {
        if (row.value("name") == "Audience Mix volume") return 20;
        if (row.value("name") == "Voice Chat Mic muted") return 30;
    }
    const auto it = ids.constFind(source);
    if (it != ids.cend()) return int(it->indexOf(id)) * 10;
    if (source == "nvidia") {
        if (id.endsWith("_temperature")) return 0;
        if (id.endsWith("_utilization")) return 10;
        if (id.endsWith("_memory_used")) return 20;
        if (id.endsWith("_power")) return 30;
    }
    if (source == "coretemp") {
        if (id.endsWith("_highest_core_temperature")) return 0;
        if (id.endsWith("_power")) return 10;
        if (id == "coretemp_speed") return 20;
    }
    if (source == "icue") {
        if (id.endsWith("_9")) return 0;
        if (id.endsWith("_led_count")) return 10;
        if (id.endsWith("_channels")) return 20;
    }
    if (source == "custom" && row.value("kind") == "number") return 0;
    return -1;
}
} // namespace

// A hardware slot or a custom source can be reused without changing its ID.
// Recheck what was shown to the user, independently of live sample values.
bool Controller::matchesWizardSuggestion(const QString &source, const QVariantMap &row, bool requirePresent) const {
    const auto id = row.value("id").toString();
    if (requirePresent && historicalReadingIds.contains(id) && !wizardOfflineReadingIds.value(source).contains(id))
        return false;
    if (requirePresent && source == "hwinfo") {
        const auto hardware = reportedReadingIds.constFind(source);
        if (hardware != reportedReadingIds.cend() && !hardware->isEmpty() && !hardware->contains(id))
            return false;
    }
    const auto current = catalog.value(id);
    return current["source"].toString() == source && readingBrowserEnabled(current)
        && !current["controlOnly"].toBool()
        && current["name"].toString() == row.value("label").toString()
        && current["unit"].toString() == row.value("unit").toString()
        && current["group"].toString() == row.value("group").toString()
        && current["kind"].toString() == row.value("kind").toString();
}

// The wizard and Share Recommended both allow offline setup with the last
// disconnected device. Superseded readings remain available for manual use.
QSet<QString> Controller::retiredRecommendations(QSet<QString> historical,
                                                 const QHash<QString, QSet<QString>> &offline) {
    for (const auto &ids : offline)
        historical.subtract(ids);
    return historical;
}

QVariantMap Controller::suggestedReadings(const QVariantList &readings, const QSet<QString> &reportedHardware,
                                         const QSet<QString> &retired) {
    struct Candidate { int rank; QVariantMap row; };
    QMap<QString, QMap<int, Candidate>> best;
    for (const auto &value : readings) {
        const auto r = value.toMap();
        const auto id = r.value("id").toString(), source = r.value("source").toString();
        if (id.isEmpty() || r.value("controlOnly").toBool() || retired.contains(id)) continue;
        // After the first report, cached rows from removed hardware must
        // not displace a current sensor, even when the feed goes stale.
        if (source == "hwinfo" && !reportedHardware.isEmpty() && !reportedHardware.contains(id)) continue;
        const auto name = r.value("name").toString(), unit = r.value("unit").toString();
        const int rank = source == "hwinfo" ? hardwareSuggestion(name, unit) : suggestion(source, id, r);
        if (rank < 0) continue;
        const bool live = r.value("available").toBool();
        const int score = rank + (live ? 0 : 100);
        auto &group = best[source];
        const auto existing = group.constFind(rank / 10);
        if (existing != group.cend() && existing->rank <= score) continue;
        group[rank / 10] = {score, {{"id", id}, {"label", name}, {"unit", unit},
                                    {"group", r.value("group")}, {"kind", r.value("kind")}, {"available", live}}};
    }
    QVariantMap results;
    for (auto it = best.cbegin(); it != best.cend(); ++it) {
        QVariantList rows;
        for (const auto &entry : it.value()) rows.append(entry.row);
        results[it.key()] = rows;
    }
    return results;
}

void Controller::refreshWizardSuggestions() {
    if (wizardReading) {
        wizardRescanRequested = true;
        return;
    }
    wizardReading = true;
    emit wizardReadingChanged();
    scanWizardSuggestions();
}

void Controller::scanWizardSuggestions() {
    wizardRescanRequested = false;
    // A large HWiNFO catalogue stays on a worker. Return only the short list,
    // without a stream of changing values that would rebuild the page on every poll.
    QtConcurrent::run([build = captureBrowserInput(true), hardware = reportedReadingIds.value("hwinfo"),
                       historical = historicalReadingIds, offline = wizardOfflineReadingIds]() mutable {
        return suggestedReadings(build().rows, hardware, retiredRecommendations(std::move(historical), offline));
    }).then(this, [this](QVariantMap groups) {
        // A module, permission or selection may have changed during the scan.
        for (auto it = groups.begin(); it != groups.end(); ++it) {
            QVariantList rows;
            for (const auto &entry : it.value().toList()) {
                auto row = entry.toMap();
                const auto id = row["id"].toString();
                if (!matchesWizardSuggestion(it.key(), row)) continue;
                row["selected"] = selected.contains(id);
                row["scope"] = (std::max)(1, publishingPolicies.value(id).toObject()["scope"].toInt(1));
                rows.append(row);
            }
            it.value() = rows;
        }
        if (!wizardRescanRequested && groups != wizardSuggestions) {
            wizardSuggestions = std::move(groups);
            emit wizardSuggestionsChanged();
        }
        // Coalesce requests during the worker scan without showing an obsolete
        // list or briefly marking the new scan as complete.
        if (wizardRescanRequested) {
            scanWizardSuggestions();
            return;
        }
        wizardReading = false;
        emit wizardReadingChanged();
    });
}

void Controller::shareWizardSuggestions(const QStringList &ids, bool enabled) {
    // Only affect the reviewed readings. In particular, never call
    // selectSensors("recommended") here: that replaces manual selections.
    bool changed = false;
    bool refreshed = false;
    bool rescan = false;
    auto groups = wizardSuggestions;
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        auto rows = it.value().toList();
        for (auto &entry : rows) {
            auto row = entry.toMap();
            const auto id = row["id"].toString();
            if (!ids.contains(id)) continue;
            // A retired sensor can still be unshared from an open review.
            if (!matchesWizardSuggestion(it.key(), row, enabled)) {
                rescan = true;
                continue;
            }
            // The cached shortlist can outlive a change in Sensors. Never
            // enable a different sharing scope from the one just reviewed.
            const int scope = (std::max)(1, publishingPolicies.value(id).toObject()["scope"].toInt(1));
            const bool isSelected = selected.contains(id);
            if (isSelected != row.value("selected").toBool()
                || (enabled && scope != row.value("scope").toInt())) {
                row["scope"] = scope;
                row["selected"] = isSelected;
                entry = row;
                refreshed = true;
                continue;
            }
            if (isSelected == enabled) continue;
            if (enabled) {
                restoreSharingScope(id);
                selected.insert(id);
            } else {
                unshareReading(id);
            }
            row["selected"] = enabled;
            row["scope"] = (std::max)(1, publishingPolicies.value(id).toObject()["scope"].toInt(1));
            entry = row;
            changed = true;
        }
        it.value() = rows;
    }
    if (rescan) refreshWizardSuggestions();
    if (!changed && !refreshed) return;
    wizardSuggestions = std::move(groups);
    if (changed) persistSelection();
    emit wizardSuggestionsChanged();
}
