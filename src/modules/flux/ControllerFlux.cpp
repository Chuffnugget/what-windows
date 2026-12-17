#include "app/Controller.h"

#include <QLocale>

namespace {
constexpr int defaultPort = 18768;
constexpr int missedUpdateTimeoutMs = 3 * 60 * 1000;

bool reservedApiPort(int port, int activePort, const QSettings &settings) {
    return port == activePort || port == settings.value("port", activePort).toInt();
}

QJsonArray fluxReadings(const FluxSample &sample = {}) {
    const auto reading = [](const QString &id, const QString &name, const QString &unit, QJsonValue value) {
        return QJsonObject{{"id", id}, {"group", "f.lux"}, {"name", name}, {"unit", unit},
                           {"kind", "number"}, {"state_class", "measurement"}, {"type", 0},
                           {"value", value}, {"available", value.isDouble()}, {"recommended", true}};
    };
    const QJsonValue missing(QJsonValue::Null);
    // bri is a ratio for connected lights. Keep the six digits sent by f.lux.
    const auto percent = qRound64(sample.brightness * 1000000) / 10000.0;
    return {reading("flux_colour_temperature", "Colour temperature", "K",
                    sample.kelvin ? QJsonValue(sample.kelvin) : missing),
            reading("flux_relative_brightness", "Relative brightness", "%",
                    sample.kelvin ? QJsonValue(percent) : missing),
            reading("flux_unit_fade", "Unit fade", "",
                    sample.unitFade ? QJsonValue(*sample.unitFade) : missing),
            reading("flux_hue_colour_temperature", "Hue colour temperature", "K",
                    sample.hueKelvin ? QJsonValue(*sample.hueKelvin) : missing)};
}
} // namespace

int Controller::fluxPort() const {
    const int port = settings.value("modules/flux/port", defaultPort).toInt();
    return port >= 1024 && port <= 65535 ? port : defaultPort;
}

bool Controller::fluxHeartbeat() const {
    return settings.value("modules/flux/heartbeat", false).toBool();
}

bool Controller::fluxConnected() const {
    return fluxReceiver.isListening() && fluxClock.isValid();
}

bool Controller::fluxFeedIssue() const {
    return moduleEnabled("flux") && (!fluxReceiver.isListening() || fluxHeartbeatExpired);
}

bool Controller::fluxCanRetry() const {
    return moduleEnabled("flux") && !fluxReceiver.isListening() && !reservedApiPort(fluxPort(), activePort, settings);
}

QString Controller::fluxStatus() const {
    if (!moduleEnabled("flux"))
        return tr("Disabled");
    if (reservedApiPort(fluxPort(), activePort, settings))
        return tr("Port %1 is reserved for the WHAT API. Choose a different f.lux port.").arg(fluxPort());
    if (!fluxReceiver.isListening())
        return tr("Could not listen on port %1. %2 Choose another port or retry.")
            .arg(fluxPort()).arg(fluxListenError);
    if (!fluxLastReceived.isValid() && fluxHeartbeatExpired)
        return tr("No update received from f.lux in three minutes. Check the Connected Lighting URL and enable one-minute updates in f.lux.");
    if (!fluxLastReceived.isValid())
        return fluxHeartbeat() ? tr("Waiting for the first one-minute update from f.lux.")
                               : tr("Waiting for f.lux. Change the colour temperature in f.lux to send an update.");
    const auto time = QLocale().toString(fluxLastReceived, QLocale::ShortFormat);
    if (!fluxConnected())
        return tr("Last update %1. Check that f.lux is running and sending updates every minute.").arg(time);
    return tr("Last update %1").arg(time);
}

void Controller::configureFlux() {
    fluxReceiver.stop();
    fluxListenError.clear();
    if (moduleEnabled("flux") && !reservedApiPort(fluxPort(), activePort, settings))
        fluxListenError = fluxReceiver.start(quint16(fluxPort()));
    resetFluxFeed();
}

void Controller::resetFluxFeed() {
    fluxExpiry.stop();
    fluxHeartbeatExpired = false;
    fluxClock.invalidate();
    fluxLastReceived = {};
    if (fluxReceiver.isListening() && fluxHeartbeat())
        fluxExpiry.start(missedUpdateTimeoutMs);
    // Allow selection before the first post. Older senders omit the last two fields.
    fluxSample = {};
    updateFluxReadings();
    emit sensorsChanged();
}

QString Controller::setFluxPort(int port) {
    if (port < 1024 || port > 65535)
        return tr("Enter a port from 1024 to 65535.");
    if (reservedApiPort(port, activePort, settings))
        return tr("Port %1 is reserved for the WHAT API. Choose a different f.lux port.").arg(port);
    if (port == fluxPort())
        return {};
    const bool enabled = moduleEnabled("flux");
    // A disabled module releases the candidate before returning. When enabled,
    // keep the bound socket so the checked port cannot be taken before activation.
    FluxReceiver check;
    const auto error = (enabled ? fluxReceiver : check).start(quint16(port));
    if (!error.isEmpty())
        return tr("Could not use port %1. %2").arg(port).arg(error);
    settings.setValue("modules/flux/port", port);
    scheduleSettingsFlush();
    if (enabled) {
        fluxListenError.clear();
        resetFluxFeed();
        publishPolicy();
    } else {
        emit changed();
    }
    return {};
}

void Controller::retryFlux() {
    if (!fluxCanRetry())
        return;
    fluxListenError = fluxReceiver.start(quint16(fluxPort()));
    if (fluxReceiver.isListening())
        resetFluxFeed();
    else
        emit changed();
}

bool Controller::copyFluxUrl() {
    return fluxReceiver.isListening() && copyTextToClipboard(fluxReceiver.url());
}

void Controller::setFluxHeartbeat(bool enabled) {
    if (enabled == fluxHeartbeat())
        return;
    settings.setValue("modules/flux/heartbeat", enabled);
    scheduleSettingsFlush();
    fluxExpiry.stop();
    fluxHeartbeatExpired = false;
    if (!enabled && !fluxConnected())
        fluxLastReceived = {};
    if (enabled && fluxReceiver.isListening()) {
        const auto remaining = fluxClock.isValid() ? missedUpdateTimeoutMs - fluxClock.elapsed() : missedUpdateTimeoutMs;
        if (remaining <= 0) {
            expireFlux();
            return;
        }
        fluxExpiry.start(int(remaining));
    }
    emit changed();
}

void Controller::acceptFlux(FluxSample sample) {
    if (!fluxReceiver.isListening())
        return;
    fluxHeartbeatExpired = false;
    fluxClock.restart();
    fluxLastReceived = QDateTime::currentDateTime();
    if (fluxHeartbeat())
        fluxExpiry.start(missedUpdateTimeoutMs);
    fluxSample = sample;
    updateFluxReadings();
}

void Controller::expireFlux() {
    fluxHeartbeatExpired = true;
    fluxClock.invalidate();
    fluxSample = {};
    updateFluxReadings();
}

void Controller::updateFluxReadings(bool controlsChanged) {
    auto rows = moduleEnabled("flux") ? fluxReadings(fluxSample) : QJsonArray{};
    const auto targets = fluxSchedule();
    auto add = [&](const char *slot, const char *id, const char *label) {
        if (!targets.contains(slot))
            return;
        rows.append(QJsonObject{{"id", id}, {"group", "f.lux"}, {"name", label}, {"unit", "K"},
                                {"kind", "number"}, {"state_class", "measurement"}, {"type", 0},
                                {"value", targets[slot].toInt()}, {"available", true}, {"recommended", false}});
    };
    add("outdoor", "flux_day_target", "Saved daytime colour temperature");
    add("indoor", "flux_evening_target", "Saved evening colour temperature");
    add("late", "flux_bedtime_target", "Saved bedtime colour temperature");
    const auto previous = reportedReadingIds.value("flux");
    bool dirty = previous.size() != rows.size();
    for (const auto &entry : rows) {
        const auto row = entry.toObject();
        const auto id = row["id"].toString();
        if (!previous.contains(id) || catalog.value(id).value("value") != row["value"])
            dirty = true;
    }
    if (dirty) {
        mergeReadings("flux", rows);
        publish();
    } else {
        emit changed();
    }
    // Extended Controls and compatibility can change without a new reading.
    if (dirty || controlsChanged)
        emit sensorsChanged();
}
