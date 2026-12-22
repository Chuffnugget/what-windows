#include "app/Controller.h"
#include "Displays.h"
#include "MonitorDdc.h"
#include <algorithm>
#include <utility>

namespace {
constexpr int freshnessMs = 30000;

bool supported(const QJsonObject &settings, const QString &feature, int value) {
    if (!settings.value(feature).isDouble())
        return false;
    if (feature == "brightness" || feature == "contrast")
        return value >= 0 && value <= 100;
    if (feature == "input" && value > 0 && value <= 255)
        for (const auto option : settings.value("inputs").toArray())
            if (option.toObject()["value"].toInt() == value)
                return true;
    return false;
}

struct WriteResult {
    QString error;
    QJsonObject values;
};
}

bool Controller::ddcEnabled() const {
    return displaysEnabled() && settings.value("modules/windows/ddc", false).toBool();
}

bool Controller::ddcReady() const {
    return ddcEnabled() && displaysReady() && ddcClock.isValid() && ddcClock.elapsed() < freshnessMs;
}

bool Controller::ddcBusy() const {
    return ddcWriting || bool(queuedDdcCommand);
}

void Controller::invalidateDdc() {
    ++*ddcGeneration;
    // A driver can remain blocked beyond the sample lifetime. Release the queue
    // now and deliver the cancelled reply after this state transition finishes.
    if (queuedDdcCommand)
        QTimer::singleShot(0, this, std::exchange(queuedDdcCommand, {}));
    ddcRefresh = true;
    ddcValues = {};
    ddcStatus.clear();
    ddcClock.invalidate();
    ddcExpiry.stop();
}

void Controller::setDdcEnabled(bool enabled) {
    changeDdcSetting("modules/windows/ddc", enabled);
}

void Controller::setDdcControl(bool enabled) {
    changeDdcSetting("controls/ddc", enabled);
}

void Controller::setDdcCloud(bool enabled) {
    changeDdcSetting("modules/windows/ddc_cloud", enabled);
}

void Controller::changeDdcSetting(const QString &key, bool enabled) {
    if (settings.value(key, false).toBool() == enabled)
        return;
    ++*commandEpoch;
    ++collectionGeneration;
    settings.setValue(key, enabled);
    scheduleSettingsFlush();
    if (key == "modules/windows/ddc") {
        invalidateDdc();
        refreshDisplayReadings();
        if (enabled)
            pollDdc();
    }
    publishPolicy();
    emit sensorsChanged();
    emit changed();
}

QJsonArray Controller::displayMonitors(bool includeDdc) const {
    auto monitors = displayInfo.value("monitors").toArray();
    if (includeDdc && !ddcValues.isEmpty()) {
        for (qsizetype i = 0; i < monitors.size(); ++i) {
            auto row = monitors.at(i).toObject();
            const auto sample = ddcValues.value(row["id"].toString()).toObject();
            if (!row["enabled"].toBool() || !row["connected"].toBool() || sample.isEmpty())
                continue;
            row["ddc"] = sample;
            monitors[i] = row;
        }
    }
    return monitors;
}

void Controller::refreshDisplayReadings() {
    auto rows = Displays::readings(displayInfo);
    if (ddcReady()) {
        for (const auto entry : displayInfo.value("monitors").toArray()) {
            const auto monitor = entry.toObject();
            const auto id = monitor["id"].toString();
            const auto values = ddcValues.value(id).toObject();
            for (const auto *feature : {"brightness", "contrast", "input"}) {
                if (!values.contains(feature))
                    continue;
                const QString key = QString::fromLatin1(feature);
                const bool input = key == "input";
                auto value = values.value(key);
                if (input)
                    for (const auto option : values.value("inputs").toArray())
                        if (option.toObject()["value"] == value) {
                            value = option.toObject()["label"];
                            break;
                        }
                rows.append(QJsonObject{
                    {"id", "win_display_" + id + "_" + key}, {"source", "windows"}, {"ddc", true},
                    {"group", "Displays / " + monitor["name"].toString()},
                    {"name", input ? "Input source" : key == "contrast" ? "Contrast" : "Brightness"},
                    {"kind", input ? "text" : "number"}, {"unit", input ? "" : "%"}, {"type", 0},
                    {"recommended", false}, {"available", true}, {"value", value}});
            }
        }
    }
    mergeReadings("windows", rows, 6);
}

void Controller::ddcUpdated() {
    refreshDisplayReadings();
    emit sensorsChanged();
    emit changed();
    publish();
}

void Controller::pollDdc() {
    if (!ddcEnabled() || !displaysReady() || !displayRollback.isEmpty() || ddcBusy() ||
        (ddcJob && ddcJob->isRunning()) || (testMode && !testDdcScan))
        return;
    if (!ddcJob)
        ddcJob = std::make_unique<BackgroundWorker>("DDC/CI monitors");
    const auto topology = displayInfo;
    const auto epoch = ddcGeneration;
    const auto version = epoch->load();
    const auto cancelled = [epoch, version] { return epoch->load() != version; };
    const auto scan = testDdcScan;
    const bool refresh = std::exchange(ddcRefresh, false);
    if (refresh)
        ddcStatus = tr("Checking the connected monitors for DDC/CI…");
    ddcJob->submit(
        [topology, scan, cancelled, refresh] {
            if (cancelled())
                return QJsonObject{};
            try {
                return scan ? scan() : MonitorDdc::scan(topology, refresh, cancelled);
            } catch (...) {
                // Deliver a failed sample so a queued edit is rejected and cleared.
                return QJsonObject{};
            }
        },
        [this, cancelled, started = sampleStart()](QJsonObject values) {
            if (!cancelled() && ddcEnabled() && displaysReady() && started.elapsed() < freshnessMs) {
                ddcClock = started;
                ddcExpiry.start(int(qMax<qint64>(1, freshnessMs - started.elapsed())));
                ddcValues = values;
                ddcStatus = values.isEmpty()
                    ? tr("No DDC/CI response. Check the monitor menu and cable, then rescan.")
                    : tr("DDC/CI available on %n monitor(s).", nullptr, values.size());
                ddcUpdated();
            }
            if (auto next = std::exchange(queuedDdcCommand, {}))
                next();
            if (ddcRefresh)
                pollDdc();
        });
}

void Controller::runDdcCommand(const QString &session, const QJsonObject &args, const QString &id,
                               QDeadlineTimer startBy, bool cloud) {
    const bool local = session.isEmpty();
    const auto reply = [this, session, id, local](bool ok, const QString &message) {
        if (!local)
            server.replyCommand(session, id, ok, message);
        if (ddcEnabled())
            ddcStatus = message;
        emit changed();
        publish();
    };
    if (!ddcEnabled() || (!local && (!settings.value("controls/ddc", false).toBool() ||
            (cloud && !settings.value("modules/windows/ddc_cloud", false).toBool())))) {
        reply(false, tr("Monitor control is disabled for this connection."));
        return;
    }
    const auto monitor = args.value("monitor").toString();
    const auto feature = args.value("feature").toString();
    const int value = args.value("value").toInt(-1);
    if (args.size() != 4 || args.value("operation") != "ddc" || monitor.size() != 24 ||
        !args.value("value").isDouble() || !ddcReady() ||
        !supported(ddcValues.value(monitor).toObject(), feature, value)) {
        reply(false, tr("Check the monitor, setting and value, then rescan if needed."));
        return;
    }
    if (ddcBusy() || !displayRollback.isEmpty() || displayCommandQueued ||
        (displayJob.isRunning() && !displayQuerying)) {
        reply(false, tr("Another display change is in progress."));
        return;
    }
    const auto lease = local ? std::shared_ptr<std::atomic_bool>{} : server.commandLease(session);
    const auto policy = commandEpoch;
    const auto epoch = ddcGeneration;
    const auto cancelled = [startBy, lease, local, policy, permission = policy->load(),
                            epoch, version = epoch->load()] {
        return startBy.hasExpired() || (!local && (!lease || !lease->load())) ||
               policy->load() != permission || epoch->load() != version;
    };
    const auto cancelMessage = tr("Monitor command expired or the display, permission or connection changed.");
    if (cancelled() || (testMode && !testDdcWrite)) {
        reply(false, cancelMessage);
        return;
    }
    if (!ddcJob)
        ddcJob = std::make_unique<BackgroundWorker>("DDC/CI monitors");
    if (ddcJob->isRunning()) {
        // Queue only one edit behind an in-progress read. Never replay it against a new target.
        queuedDdcCommand = [=] {
            if (cancelled())
                reply(false, cancelMessage);
            else
                runDdcCommand(session, args, id, startBy, cloud);
        };
    } else {
        ddcWriting = true;
        const auto write = testDdcWrite;
        const auto topology = displayInfo;
        ddcJob->submit(
            [=] {
                WriteResult result;
                try {
                    if (cancelled())
                        result.error = cancelMessage;
                    else if (write)
                        result.error = write(monitor, feature, value, cancelled, result.values);
                    else
                        result.error = MonitorDdc::write(topology, monitor, feature, value, cancelled, result.values);
                } catch (...) {
                    result.error = "Could not verify the monitor setting. Rescan before retrying.";
                }
                return result;
            },
            [=](WriteResult result) {
                ddcWriting = false;
                if (!result.error.isEmpty()) {
                    reply(false, result.error);
                } else {
                    // Switching input can itself trigger a topology change.
                    if (!cancelled() && ddcReady()) {
                        if (result.values.isEmpty())
                            ddcValues.remove(monitor);
                        else
                            ddcValues[monitor] = result.values;
                        refreshDisplayReadings();
                    }
                    reply(true, feature == "input" ? tr("Input switch requested.") : tr("Monitor setting verified."));
                }
                emit sensorsChanged();
                if (ddcRefresh)
                    pollDdc();
            });
    }
    ddcStatus = tr("Updating monitor…");
    emit changed();
    emit sensorsChanged();
    publish();
}
