#include "app/Controller.h"
#include "FluxControls.h"

namespace {
const QStringList &remoteActions() {
    static const QStringList actions{"brighter", "dimmer", "warmer", "cooler", "toggle_disable",
                                     "toggle_darkroom", "toggle_grayscale"};
    return actions;
}
const QString prefix = QStringLiteral("modules/flux/");
}

QVariantList Controller::fluxActions() const {
    // The command handler independently checks the remote allowlist and current permissions.
    static const auto action = [](const QString &operation, const QString &label, const QString &keywords) {
        return QVariantMap{{"operation", operation}, {"label", label}, {"keywords", keywords},
                           {"localOnly", !remoteActions().contains(operation)}};
    };
    static const QVariantList actions{
        action("dimmer", tr("Dimmer"), "brightness"),
        action("brighter", tr("Brighter"), "brightness"),
        action("warmer", tr("Warmer"), "colour color temperature kelvin schedule"),
        action("cooler", tr("Cooler"), "colour color temperature kelvin schedule"),
        action("toggle_disable", tr("Pause 1 Hour / Resume"), "disable"),
        action("toggle_darkroom", tr("Toggle Darkroom"), "dark room"),
        action("toggle_grayscale", tr("Toggle Grayscale"), "greyscale"),
        action("open_settings", tr("Open f.lux Settings"), "presets schedule")};
    return actions;
}

bool Controller::fluxExtended() const {
    return moduleEnabled("flux") && settings.value(prefix + "extended", false).toBool();
}

bool Controller::fluxPermitted(const char *permission) const {
    return fluxExtended() && settings.value(prefix + permission, false).toBool();
}

bool Controller::fluxControlsAvailable() const {
    return fluxExtended() && fluxProbeData["supported"].toBool() && fluxProbeData["running"].toBool();
}

QString Controller::fluxControlsStatus() const {
    if (!fluxExtended())
        return tr("Extended Controls are off.");
    return fluxProbeData["status"].toString(tr("Checking the installed f.lux version…"));
}

QVariantMap Controller::fluxSchedule() const {
    QVariantMap result;
    if (fluxExtended())
        for (const auto *key : {"outdoor", "indoor", "late"}) {
            const auto value = fluxProbeData.value(key);
            if (value.isDouble() && value.toInt() > 0)
                result[key] = value.toInt();
        }
    return result;
}

QJsonObject Controller::fluxShared() const {
    const bool permitted = fluxPermitted("ha_control"), available = fluxControlsAvailable();
    return {{"extended_enabled", fluxExtended()}, {"control_enabled", permitted}, {"available", available},
            {"cloud", permitted && fluxPermitted("cloud_control")},
            {"actions", permitted && available ? QJsonArray::fromStringList(remoteActions()) : QJsonArray{}}};
}

void Controller::setFluxExtended(bool enabled) {
    if ((enabled && !moduleEnabled("flux")) || settings.value(prefix + "extended", false).toBool() == enabled)
        return;
    settings.setValue(prefix + "extended", enabled);
    if (!enabled)
        for (const auto *key : {"local_control", "ha_control", "cloud_control"})
            settings.setValue(prefix + key, false);
    scheduleSettingsFlush();
    configureFluxExtended();
    publishPolicy();
}

void Controller::setFluxPermission(const char *key, bool enabled) {
    if ((enabled && !fluxExtended()) || settings.value(prefix + key, false).toBool() == enabled)
        return;
    ++*fluxEpoch;
    settings.setValue(prefix + key, enabled);
    if (!enabled && QLatin1StringView(key) == QLatin1StringView("ha_control"))
        settings.setValue(prefix + "cloud_control", false);
    scheduleSettingsFlush();
    publishPolicy();
    emit sensorsChanged();
}

void Controller::setFluxLocalControl(bool enabled) { setFluxPermission("local_control", enabled); }
void Controller::setFluxHaControl(bool enabled) { setFluxPermission("ha_control", enabled); }
void Controller::setFluxCloudControl(bool enabled) {
    if (!enabled || fluxPermitted("ha_control"))
        setFluxPermission("cloud_control", enabled);
}

void Controller::configureFluxExtended() {
    ++*fluxEpoch;
    ++fluxProbeGeneration;
    fluxProbeTimer.stop();
    fluxProbeData = {};
    fluxProbePending = false;
    updateFluxReadings(true);
    if (fluxExtended()) {
        fluxProbeTimer.start();
        refreshFluxControls();
    } else {
        // Allow one replacement when a native probe stalls. Further toggles
        // reuse the replacement until the retiring thread really finishes.
        if (fluxWorker && !fluxWorker->isRunning()) {
            fluxWorker.reset();
        } else if (fluxWorker && !fluxProbeDraining) {
            fluxProbeDraining = true;
            fluxWorker->notifyWhenStopped(this, [this] { fluxProbeDraining = false; });
            fluxWorker.reset();
        }
        if (!fluxControlBusy && fluxCommandWorker)
            fluxCommandWorker.release()->deleteLater();
    }
}

void Controller::refreshFluxControls() {
    if (!fluxExtended())
        return;
    if (!fluxWorker)
        fluxWorker = std::make_unique<BackgroundWorker>("f.lux settings", nullptr, 0);
    if (fluxWorker->isRunning()) {
        fluxProbePending = true;
        return;
    }
    fluxProbePending = false;
    const auto generation = fluxProbeGeneration;
    const auto probe = fluxProbeOverride;
    const bool testing = testMode;
    fluxWorker->submit([probe, testing]() -> QJsonObject {
        try {
            if (probe)
                return probe();
            if (testing)
                return {{"status", "f.lux Extended Controls are isolated in test mode."}};
            return FluxControls::probe();
        } catch (...) {
            return {{"status", tr("Could not check the running f.lux application.")}};
        }
    }, [this, generation](const QJsonObject &result) {
        if (generation == fluxProbeGeneration && fluxExtended() && result != fluxProbeData) {
            fluxProbeData = result;
            updateFluxReadings(true);
            publish();
        }
        if (!fluxExtended() && fluxWorker)
            fluxWorker.release()->deleteLater();
        else if (fluxProbePending)
            refreshFluxControls();
    });
}

void Controller::requestFluxControl(const QString &operation) {
    handleFluxCommand({}, {{"args", QJsonObject{{"operation", operation}}}}, QDeadlineTimer(5000));
}

void Controller::handleFluxCommand(const QString &session, const QJsonObject &command, QDeadlineTimer startBy) {
    const bool local = session.isEmpty();
    const auto reply = [this, session, id = command["id"].toString()](bool ok, const QString &message) {
        if (session.isEmpty())
            emit fluxControlResult(ok, message);
        else
            server.replyCommand(session, id, ok, message);
    };
    const auto args = command["args"].toObject();
    const auto action = args["operation"].toString();
    if (args.size() != 1 || (!remoteActions().contains(action) && !(local && action == "open_settings"))) {
        reply(false, tr("Unknown f.lux action."));
        return;
    }
    if (!fluxPermitted(local ? "local_control" : "ha_control") ||
        (!local && command.value("_flux_cloud").toBool() && !fluxPermitted("cloud_control"))) {
        reply(false, tr("f.lux control is disabled for this connection."));
        return;
    }
    if (!fluxControlsAvailable()) {
        reply(false, fluxControlsStatus());
        return;
    }
    if (fluxControlBusy) {
        reply(false, tr("Another f.lux action is being sent."));
        return;
    }
    auto lease = local ? std::shared_ptr<std::atomic_bool>{} : server.commandLease(session);
    if ((!local && (!lease || !lease->load())) || startBy.hasExpired()) {
        reply(false, tr("The f.lux request expired."));
        return;
    }
    if (!fluxCommandWorker)
        fluxCommandWorker = std::make_unique<BackgroundWorker>("f.lux actions", nullptr, 0);
    fluxControlBusy = true;
    emit changed();
    const auto dispatch = fluxDispatchOverride;
    const bool testing = testMode;
    const auto epoch = fluxEpoch, policy = commandEpoch;
    const auto deadline = qMin(startBy, QDeadlineTimer(5000, Qt::PreciseTimer));
    const auto cancelled = [lease, epoch, generation = epoch->load(), policy, revision = policy->load(), deadline] {
        return (lease && !lease->load()) || generation != epoch->load() || revision != policy->load() || deadline.hasExpired();
    };
    fluxCommandWorker->submit([dispatch, testing, action, cancelled]() -> QString {
        if (cancelled())
            return tr("The f.lux connection or permission changed before dispatch.");
        try {
            if (dispatch)
                return dispatch(action, cancelled);
            if (testing)
                return tr("Live f.lux actions are disabled in test mode.");
            return FluxControls::dispatch(action, cancelled);
        } catch (...) {
            return tr("Could not confirm delivery to f.lux. Check its current setting before trying again.");
        }
    }, [this, reply](const QString &error) {
        fluxControlBusy = false;
        if (!fluxExtended())
            fluxCommandWorker.release()->deleteLater();
        reply(error.isEmpty(), error.isEmpty() ? tr("Sent to f.lux.") : error);
        emit changed();
        if (fluxExtended())
            QTimer::singleShot(500, this, &Controller::refreshFluxControls);
    });
}
