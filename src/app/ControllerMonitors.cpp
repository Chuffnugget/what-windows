#include "app/Controller.h"
#include "modules/network/NetworkTools.h"

void Controller::initMonitors() {
    connect(&obs, &ObsMonitor::sample, this, &Controller::acceptObs);
    connect(&networkPoll, &QTimer::timeout, this, &Controller::pollNetwork);
    networkJob.onStatus = [this](const QString &issue) {
        // The worker frees its slot here on both success and exception. If a
        // pre-sleep poll blocked the resume scan, replace it once when active.
        if (networkJobGeneration != networkGeneration) {
            pollNetwork();
            return;
        }
        workerStatus("PC connectivity", issue);
        if (!issue.isEmpty()) {
            networkClock.invalidate();
            networkData = {{"connected", false}, {"status", tr("Windows could not report connectivity.")}};
            refreshNetworkReadings();
        }
    };
    probeJob.onStatus = [this](const QString &issue) {
        if (issue.isEmpty() || !probeBusy || !moduleEnabled("network")) return;
        acceptProbe({{"status","Windows could not finish the host check. Try again."}});
    };
    configureMonitor("obs");
    configureMonitor("network");
}

void Controller::configureMonitor(const QString &source) {
    if (source == "obs") {
        resetObsMonitoring(windowsSuspended);
    } else {
        probeData = {};
        probeBusy = false;
        resetNetworkPolling(windowsSuspended);
    }
}

void Controller::resetObsMonitoring(bool suspended) {
    const auto generation = ++obsGeneration;
    const bool enabled = moduleEnabled("obs");
    obsClock.invalidate();
    const auto status = !enabled ? "Disabled" : suspended ? "Waiting for Windows to resume…" : "Connecting to OBS…";
    obsData = {{"connected", false}, {"status", status}};
    mergeReadings("obs", enabled ? ObsMonitor::readings({},false) : QJsonArray{});
    // Retire the previous socket and its retry timer before waiting for Windows.
    const bool active = enabled && !suspended;
    const bool saved = active && settings.contains("modules/obs/password");
    obs.configure(active && !saved && !testMode, settings.value("modules/obs/port", 4455).toInt(),
                  {}, settings.value("modules/obs/poll_ms", 2000).toInt());
    if (!saved) return;
    if (!obsPasswordJob) obsPasswordJob = std::make_unique<BackgroundWorker>("OBS password");
    if (obsPasswordJob->isRunning()) return;
    obsPasswordJob->submit(
        [encrypted = settings.value("modules/obs/password").toByteArray(),
         read = testObsPasswordReader]() -> std::optional<QByteArray> {
            try {
                return read ? read(encrypted) : unprotectSecret(encrypted);
            } catch (...) {
                return std::nullopt; // Never forward credential errors to diagnostics.
            }
        },
        [this, generation](const std::optional<QByteArray> &password) {
            if (windowsSuspended || !moduleEnabled("obs")) return;
            if (generation != obsGeneration) {
                // Coalesce edits and resumes. Clearing the password already restarted OBS.
                if (settings.contains("modules/obs/password")) resetObsMonitoring(false);
                return;
            }
            if (!password) {
                acceptObs(false, "Saved OBS password unavailable. Enter it again or forget it.",
                          ObsMonitor::readings({}, false));
                return;
            }
            obs.configure(!testMode, settings.value("modules/obs/port", 4455).toInt(),
                          *password, settings.value("modules/obs/poll_ms", 2000).toInt());
        });
}

QJsonObject Controller::readerState(QJsonObject data, bool enabled, bool fresh) {
    if (!enabled) {
        data["connected"] = false;
        data["status"] = tr("Disabled");
    } else if (!fresh && data.value("connected").toBool()) {
        // Only supersede a previous success. Preserve actionable reader errors.
        data["connected"] = false;
        data["status"] = tr("Readings have stopped updating. Check the source application and retry.");
    }
    return data;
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
    const auto status = !enabled ? "Disabled" : suspended ? "Waiting for Windows to resume…" : "Checking connectivity…";
    networkData = {{"connected",false},{"status",status}};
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
    if (windowsSuspended || !networkPoll.isActive() || networkJob.isRunning() || !moduleEnabled("network") ||
        (testMode && !testNetworkPoll)) return;
    networkJobGeneration = networkGeneration;
    networkJob.submit([read = testNetworkPoll] { return read ? read() : NetworkTools::connectivity(); },
        [this,generation = networkGeneration,started = sampleStart()](const QJsonObject &data) {
            if (generation != networkGeneration || !moduleEnabled("network")) return;
            networkData = data;
            networkClock = started;
            refreshNetworkReadings();
        });
}

bool Controller::checkNetwork(const QString &target, bool ping) {
    if (windowsSuspended || !moduleEnabled("network") || probeBusy || probeJob.isRunning() ||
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
