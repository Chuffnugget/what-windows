#include "app/Controller.h"
#include "modules/network/NetworkTools.h"

void Controller::initMonitors() {
    connect(&obs, &ObsMonitor::sample, this, &Controller::acceptObs);
    connect(&networkPoll, &QTimer::timeout, this, &Controller::pollNetwork);
    networkJob.onStatus = [this](const QString &issue) { workerStatus("PC connectivity", issue); };
    probeJob.onStatus = [this](const QString &issue) {
        if (issue.isEmpty() || !probeBusy || !moduleEnabled("network")) return;
        acceptProbe({{"status","Windows could not finish the host check. Try again."}});
    };
    configureMonitor("obs");
    configureMonitor("network");
}

void Controller::configureMonitor(const QString &source) {
    if (source == "obs") {
        resetObsMonitoring(false);
    } else {
        probeData = {};
        probeBusy = false;
        resetNetworkPolling(false);
    }
}

void Controller::resetObsMonitoring(bool suspended) {
    const bool enabled = moduleEnabled("obs");
    obsClock.invalidate();
    const auto status = !enabled ? "Disabled" : suspended ? "Waiting for Windows to resume…" : "Connecting to OBS…";
    obsData = {{"connected", false}, {"status", status}};
    mergeReadings("obs", enabled ? ObsMonitor::readings({},false) : QJsonArray{});
    QByteArray password;
    if (enabled && !suspended && settings.contains("modules/obs/password")) {
        try {
            password = unprotectSecret(settings.value("modules/obs/password").toByteArray());
        } catch (const std::exception &) {
            obs.configure(false, 4455, {}, 2000);
            obsData["status"] = "Saved OBS password unavailable. Enter it again or forget it.";
            obsClock.start();
            return;
        }
    }
    obs.configure(enabled && !suspended && !testMode, settings.value("modules/obs/port",4455).toInt(),
                  password, settings.value("modules/obs/poll_ms",2000).toInt());
}

bool Controller::obsHealthy() const {
    if (!obsData["connected"].toBool() || !obsClock.isValid() || !moduleEnabled("obs"))
        return false;
    const int interval = qBound(500, settings.value("modules/obs/poll_ms", 2000).toInt(), 60000);
    return obsClock.elapsed() < qMax(15000, interval * 3);
}

QJsonObject Controller::currentObsData() const {
    if (obsData["connected"].toBool() && !obsHealthy())
        return {{"connected", false}, {"status", tr("OBS readings have stopped updating.")}};
    return obsData;
}

void Controller::resetNetworkPolling(bool suspended) {
    ++networkGeneration;
    networkPoll.stop();
    networkClock.invalidate();
    const bool enabled = moduleEnabled("network");
    networkData = {{"connected",false},{"status",enabled ? "Checking connectivity…" : "Disabled"}};
    // Keep completed one-time checks across sleep. Never replay an interrupted check.
    if (probeBusy) {
        probeBusy = false;
        probeData["status"] = "Host check interrupted by sleep. Try again.";
    }
    mergeReadings("network", enabled ? NetworkTools::readings({}, probeData) : QJsonArray{});
    if (enabled && !suspended && (!testMode || testNetworkPoll)) {
        networkPoll.start(qBound(2000,settings.value("modules/network/poll_ms",10000).toInt(),60000));
        pollNetwork();
    }
}

bool Controller::saveObs(int port, const QString &password, bool clear) {
    if (port < 1 || port > 65535 || password.size() > 1024 || password.contains(QChar::Null)) return false;
    if (clear) settings.remove("modules/obs/password");
    else if (!password.isEmpty()) {
        try {
            settings.setValue("modules/obs/password", protectSecret(password.toUtf8()));
        } catch (const std::exception &) {
            return false;
        }
    }
    settings.setValue("modules/obs/port",port);
    scheduleSettingsFlush();
    configureMonitor("obs");
    publishPolicy();
    emit changed();
    emit sensorsChanged();
    return true;
}

void Controller::acceptObs(bool connected, const QString &status, const QJsonArray &rows) {
    if (!moduleEnabled("obs")) return;
    obsClock.start();
    obsData = {{"connected",connected},{"status",status}};
    mergeReadings("obs",rows);
    publish();
    emit changed();
    emit sensorsChanged();
}

bool Controller::networkSampleFresh() const {
    const int interval = qBound(2000, settings.value("modules/network/poll_ms",10000).toInt(), 60000);
    return networkClock.isValid() && networkClock.elapsed() < qMax(30000, interval * 3);
}

bool Controller::networkHealthy() const {
    return moduleEnabled("network") && networkSampleFresh() && networkData["connected"].toBool();
}

void Controller::pollNetwork() {
    if (!networkPoll.isActive() || networkJob.isRunning() || !moduleEnabled("network") ||
        (testMode && !testNetworkPoll)) return;
    networkJob.submit([read = testNetworkPoll] { return read ? read() : NetworkTools::connectivity(); },
        [this,generation = networkGeneration,started = sampleStart()](const QJsonObject &data) {
            if (generation != networkGeneration) {
                // A pre-sleep call occupied the worker when we tried to resume.
                // The timer is inactive if still suspended or disabled.
                pollNetwork();
                return;
            }
            if (!moduleEnabled("network")) return;
            networkData = data;
            networkClock = started;
            refreshNetworkReadings();
        });
}

bool Controller::checkNetwork(const QString &target, bool ping) {
    if (!moduleEnabled("network") || probeBusy || probeJob.isRunning() ||
            !NetworkTools::validTarget(target) || testMode) return false;
    probeBusy = true;
    probeJob.submit([target,ping] { return NetworkTools::check(target,ping); },
        [this,generation = networkGeneration](const QJsonObject &data) {
            if (generation != networkGeneration || !moduleEnabled("network")) return;
            acceptProbe(data);
        });
    emit changed();
    return true;
}

void Controller::acceptProbe(const QJsonObject &data) {
    probeBusy = false;
    probeData["status"] = data.value("status");
    // Numeric addresses skip DNS. Resolve never sends a ping. Preserve the
    // previous result of the other operation until that operation runs again.
    if (data.contains("resolved")) {
        probeData["resolved"] = data.value("resolved");
        probeData["dns_ms"] = data.value("dns_ms");
    }
    if (data.contains("reachable")) {
        probeData["reachable"] = data.value("reachable");
        probeData["ping_ms"] = data.value("ping_ms");
    }
    refreshNetworkReadings();
}

void Controller::refreshNetworkReadings() {
    mergeReadings("network",NetworkTools::readings(networkData,probeData));
    publish();
    emit changed();
    emit sensorsChanged();
}
