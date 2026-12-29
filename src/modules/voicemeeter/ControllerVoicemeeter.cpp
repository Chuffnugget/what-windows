#include "app/Controller.h"
#include <algorithm>
#include <utility>

bool Controller::voicemeeterHealthy() const {
    return moduleEnabled("voicemeeter") && voicemeeterData.value("connected").toBool() &&
           voicemeeterClock.isValid() && voicemeeterClock.elapsed() < 15000;
}

QVariantMap Controller::voicemeeterState() const {
    auto state = voicemeeterUi;
    state["enabled"] = moduleEnabled("voicemeeter");
    const auto current = readerState(voicemeeterData, state.value("enabled").toBool(), voicemeeterHealthy());
    state["connected"] = current["connected"].toBool();
    state["status"] = current["status"].toString();
    state["control_enabled"] = settings.value("modules/voicemeeter/control", false).toBool();
    state["cloud"] = settings.value("modules/voicemeeter/cloud", false).toBool();
    return state;
}

QJsonObject Controller::voicemeeterShared() const {
    // SDK diagnostics, MIDI, local device identifiers and unselected levels belong to the PC.
    const bool enabled = moduleEnabled("voicemeeter");
    const bool control = enabled && settings.value("modules/voicemeeter/control", false).toBool();
    const bool connected = voicemeeterHealthy();
    QJsonObject state{{"enabled", enabled}, {"connected", connected},
                      {"control_enabled", control}, {"cloud", settings.value("modules/voicemeeter/cloud", false).toBool()}};
    for (const auto key : {"edition", "version"})
        if (voicemeeterData.contains(key)) state[key] = voicemeeterData.value(key);
    if (control && connected) {
        QJsonArray channels;
        for (const auto &row : voicemeeterData.value("channels").toArray()) {
            const auto local = row.toObject();
            QJsonObject shared;
            for (const auto key : {"id", "name", "gain", "muted", "controls"})
                if (local.contains(key)) shared[key] = local.value(key);
            channels.append(shared);
        }
        state["channels"] = channels;
    }
    return state;
}

void Controller::saveVoicemeeter(bool enabled, bool control, bool cloud) {
    const bool wasEnabled = moduleEnabled("voicemeeter");
    ++*commandEpoch;
    settings.setValue("modules/voicemeeter/enabled", enabled);
    settings.setValue("modules/voicemeeter/control", control);
    settings.setValue("modules/voicemeeter/cloud", cloud);
    scheduleSettingsFlush();
    if (wasEnabled != enabled)
        configureVoicemeeter();
    emit voicemeeterChanged();
    publishPolicy();
    emit sensorsChanged();
    emit changed();
}

void Controller::configureVoicemeeter() {
    voicemeeterTimer.stop();
    voicemeeterMeterTimer.stop();
    ++voicemeeterGeneration;
    const bool enabled = moduleEnabled("voicemeeter");
    voicemeeterClock.invalidate();
    voicemeeterData = {
        {"connected", false}, {"status", enabled ? "Connecting…" : "Disabled"}, {"channels", QJsonArray{}}};
    voicemeeterUi = voicemeeterData.toVariantMap();
    voicemeeterLastSample = {};
    if (reportedReadingIds.contains("voicemeeter"))
        mergeReadings("voicemeeter", {});
    if (enabled && !testMode) {
        if (!voicemeeterJob)
            voicemeeterJob = std::make_unique<BackgroundWorker>("Voicemeeter mixer");
        if (!voicemeeterRemote)
            voicemeeterRemote = std::make_shared<VoicemeeterRemote>();
        voicemeeterTimer.start(1000);
        pollVoicemeeter();
    } else if (!enabled && voicemeeterRemote) {
        voicemeeterLogoutPending = true;
        drainVoicemeeterCommands();
    }
}

void Controller::pollVoicemeeter() {
    if (!moduleEnabled("voicemeeter"))
        return;
    if (voicemeeterData.value("connected").toBool() && !voicemeeterHealthy()) {
        ++voicemeeterGeneration;
        auto expired = voicemeeterData;
        expired["connected"] = false;
        expired["channels"] = QJsonArray{};
        expired["status"] = "Readings have stopped updating. Check Voicemeeter and retry.";
        applyVoicemeeterSample(expired);
    }
    if (!voicemeeterRemote || voicemeeterJob->isRunning())
        return;
    const auto remote = voicemeeterRemote;
    const auto generation = voicemeeterGeneration;
    const QDeadlineTimer deadline(15000, Qt::PreciseTimer);
    voicemeeterJob->submit([remote] { return remote->read(); },
                           [this, generation, deadline](const QJsonObject &state) {
                               if (generation == voicemeeterGeneration && !deadline.hasExpired() &&
                                   (!voicemeeterData.value("connected").toBool() || voicemeeterHealthy())) {
                                   voicemeeterTimer.setInterval(state["connected"].toBool() ? 1000 : 5000);
                                   acceptVoicemeeter(state);
                               }
                               drainVoicemeeterCommands();
                           });
}

void Controller::acceptVoicemeeter(const QJsonObject &sample) {
    voicemeeterClock.restart();
    applyVoicemeeterSample(sample);
}

void Controller::applyVoicemeeterSample(const QJsonObject &sample) {
    if (sample == voicemeeterLastSample) return;
    voicemeeterLastSample = sample;
    auto controls = sample;
    auto channels = controls.value("channels").toArray();
    for (qsizetype i = 0; i < channels.size(); ++i) {
        auto channel = channels.at(i).toObject();
        if (channel.contains("level")) {
            channel.remove("level");
            channels.replace(i, channel);
        }
    }
    if (controls.contains("channels")) controls["channels"] = channels;
    bool publishControls = false;
    if (controls != voicemeeterData) {
        const auto previous = voicemeeterShared();
        const bool statusChanged = controls.value("status") != voicemeeterData.value("status");
        if (statusChanged) log("Voicemeeter: " + controls.value("status").toString());
        voicemeeterData = controls;
        voicemeeterUi = controls.toVariantMap();
        updateVoicemeeterMeterTimer();
        emit voicemeeterChanged();
        publishControls = statusChanged || voicemeeterShared() != previous;
    }
    const auto update = prepareReadingsUpdate("voicemeeter")(VoicemeeterRemote::readings(sample));
    applyReadingsUpdate("voicemeeter", update);
    // Meter peaks are intentionally absent from the controls. They are still
    // independently selectable sensors, even when remote control is disabled.
    const bool publishReadings = update.disappeared.intersects(selected) ||
        std::any_of(update.sourceIds.cbegin(), update.sourceIds.cend(), [&](const QString &id) {
            return selected.contains(id) && update.before.value(id) != update.after.value(id);
        });
    if (publishControls || publishReadings)
        publish();
    emit sensorsChanged();
}

void Controller::drainVoicemeeterCommands() {
    if (!voicemeeterJob || voicemeeterJob->isRunning())
        return;
    if (voicemeeterLogoutPending) {
        voicemeeterLogoutPending = false;
        voicemeeterJob->submit([remote = voicemeeterRemote] {
            remote->disconnect();
            return true;
        }, [this](bool) {
            drainVoicemeeterCommands();
            if (moduleEnabled("voicemeeter"))
                pollVoicemeeter();
        });
    } else if (!voicemeeterQueue.isEmpty()) {
        voicemeeterQueue.takeFirst()();
    } else if (!moduleEnabled("voicemeeter")) {
        voicemeeterRemote.reset();
        voicemeeterJob.release()->deleteLater();
    }
}

void Controller::watchVoicemeeterMeter(QObject *viewer, const QString &channelId) {
    if (!viewer) return;
    auto it = voicemeeterViewers.find(viewer);
    if (channelId.isEmpty()) {
        if (it == voicemeeterViewers.end()) return;
        disconnect(it->cleanup);
        voicemeeterViewers.erase(it);
    } else if (it != voicemeeterViewers.end()) {
        it->channel = channelId;
    } else {
        const auto cleanup = connect(viewer, &QObject::destroyed, this, [this, viewer] {
            voicemeeterViewers.remove(viewer);
            updateVoicemeeterMeterTimer();
        });
        voicemeeterViewers.insert(viewer, {channelId, cleanup});
    }
    updateVoicemeeterMeterTimer();
}

void Controller::updateVoicemeeterMeterTimer() {
    const bool needed = !voicemeeterViewers.isEmpty() && voicemeeterHealthy() &&
                        voicemeeterData.value("capabilities").toArray().contains("level");
    if (needed && !voicemeeterMeterTimer.isActive()) voicemeeterMeterTimer.start();
    else if (!needed) voicemeeterMeterTimer.stop();
}

void Controller::sampleVoicemeeterMeters() {
    if (!voicemeeterJob || !voicemeeterRemote || voicemeeterJob->isRunning()) return;
    if (!voicemeeterQueue.isEmpty()) {
        drainVoicemeeterCommands();
        return;
    }
    if (!voicemeeterClock.isValid() || voicemeeterClock.hasExpired(1000)) {
        pollVoicemeeter();
        return;
    }
    QSet<QString> channels;
    for (const auto &watch : std::as_const(voicemeeterViewers))
        channels.insert(watch.channel);
    const auto generation = voicemeeterGeneration;
    voicemeeterJob->submit([remote = voicemeeterRemote, channels] {
        QJsonObject levels;
        for (const auto &channel : channels) {
            const auto level = remote->sampleMeter(channel).value("level");
            levels.insert(channel, level.isDouble() ? level : QJsonValue(QJsonValue::Null));
        }
        return levels;
    }, [this, generation](const QJsonObject &levels) {
        if (generation == voicemeeterGeneration && voicemeeterHealthy() && voicemeeterMeterTimer.isActive()) {
            for (auto it = levels.begin(); it != levels.end(); ++it)
                emit voicemeeterMeterSample(it.key(), it.value().toDouble(qQNaN()));
        }
        drainVoicemeeterCommands();
    });
}

void Controller::voicemeeterCommand(const QVariantMap &args) {
    handleVoicemeeterCommand({}, {{"args", QJsonObject::fromVariantMap(args)}}, QDeadlineTimer(5000));
}

void Controller::handleVoicemeeterCommand(const QString &session, const QJsonObject &command,
                                          QDeadlineTimer startBy) {
    auto args = command["args"].toObject();
    const bool local = session.isEmpty();
    const QString requestId = local ? args.take("request_id").toString() : QString{};
    const auto reply = [this, session, id = command["id"].toString(), channel = args["channel"].toString(),
                        parameter = args["parameter"].toString(), requestId](const QString &error, const QVariant &value = {}) {
        if (session.isEmpty()) {
            if (!requestId.isEmpty())
                emit localVoicemeeterResult(requestId, error.isEmpty(), value, error);
            else
                emit localVoicemeeterFinished(channel, parameter, error.isEmpty(), error);
        } else {
            server.replyCommand(session, id, error.isEmpty(),
                                error.isEmpty() ? QString("Mixer change accepted.") : error);
        }
    };
    if (!moduleEnabled("voicemeeter") ||
        (!session.isEmpty() && !settings.value("modules/voicemeeter/control", false).toBool())) {
        reply("Enable Voicemeeter and its Home Assistant control permission first.");
        return;
    }
    const bool sdkOperation = args.contains("op");
    if (!local && sdkOperation) {
        reply("This Voicemeeter operation is only available on the PC.");
        return;
    }
    if (!voicemeeterRemote || !voicemeeterJob || (!sdkOperation && !voicemeeterHealthy())) {
        reply("Voicemeeter is unavailable.");
        return;
    }
    if (voicemeeterQueue.size() >= 16) {
        reply("Voicemeeter is busy. Try again.");
        return;
    }
    const auto lease = session.isEmpty() ? std::shared_ptr<std::atomic_bool>{} : server.commandLease(session);
    if (!session.isEmpty() && !lease) {
        reply("Session expired.");
        return;
    }
    const auto epoch = commandEpoch;
    const auto generation = epoch->load();
    const auto cancelled = [lease, epoch, generation, startBy] {
        return (lease && !lease->load()) || epoch->load() != generation || startBy.hasExpired();
    };
    const auto remote = voicemeeterRemote;
    voicemeeterQueue.append(std::function<void()>([this, remote, args, cancelled, reply, local, sdkOperation] {
        const bool unavailable = !sdkOperation && !voicemeeterHealthy();
        voicemeeterJob->submit([remote, args, cancelled, local, unavailable]() -> QJsonObject {
                                   if (cancelled())
                                       return {{"ok", false}, {"error", "Voicemeeter request expired or its permission changed."}};
                                   if (unavailable)
                                       return {{"ok", false}, {"error", "Voicemeeter is unavailable."}};
                                   return remote->execute(args, cancelled, local);
                               },
                               [this, reply](const QJsonObject &result) {
                                   reply(result.value("ok").toBool() ? QString{} :
                                         result.value("error").toString("Voicemeeter request failed."),
                                         result.value("value").toVariant());
                                   drainVoicemeeterCommands();
                                   if (moduleEnabled("voicemeeter"))
                                       pollVoicemeeter();
                               });
    }));
    drainVoicemeeterCommands();
}
