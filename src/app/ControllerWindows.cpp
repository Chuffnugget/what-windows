#include "app/Architecture.h"
#include "app/AppRuntime.h"
#include "app/SensorPresentation.h"
#include "app/SensorSearch.h"
#include "app/SettingsStore.h"
#include "modules/windows/media/MediaSessions.h"
#include "app/Controller.h"
#include "app/PackageIdentity.h"
#include "modules/windows/commands/WindowsCommands.h"
#include <windows.h>
#include <wtsapi32.h>
#include <dbt.h>
#include <QtConcurrent>
#include <QApplication>
#include <QProcess>
#include <QJsonDocument>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <utility>

namespace {
// Bound only the optional cache of readings no longer reported by their collector.
constexpr qsizetype historicalCacheSize = 9990;

int readingScope(const QString &source, const QString &id, const QJsonObject &row) {
    if (source == "icue")
        return row.value("icueAutomation").toBool() ? 4 : 5;
    if (id.startsWith("win_opt_"))
        return OptionalWindows::scopeForId(id);
    if (id.startsWith("win_media_"))
        return 7;
    if (id.startsWith("win_display_"))
        return 6;
    if (id.startsWith("win_disk_"))
        return 3;
    if (id.startsWith("win_security_") || id.startsWith("win_events_") || id.startsWith("win_notifications_"))
        return 2;
    return 1;
}

void normaliseReadingMetadata(QJsonObject &row, const QString &id) {
    // HA validates every name, even on unavailable rows. Avoid allocating a
    // QString per sample for the usual case of a nonempty provider label.
    const auto name = row.value(u"name");
    const auto label = name.toStringView();
    if (label.isEmpty() || (label.front().isSpace() && name.toString().trimmed().isEmpty()))
        row["name"] = id;
}

bool sameReadingMetadata(const QJsonObject &before, const QJsonObject &after) {
    // persistCatalog omits these two live fields. Walk the sorted JSON keys in
    // place, so changing thousands of samples does not allocate metadata copies.
    const auto skipLive = [](auto &it, auto end) {
        while (it != end && (it.keyView() == u"value" || it.keyView() == u"available"))
            ++it;
    };
    auto a = before.constBegin(), b = after.constBegin();
    for (;;) {
        skipLive(a, before.constEnd());
        skipLive(b, after.constEnd());
        if (a == before.constEnd() || b == after.constEnd())
            return a == before.constEnd() && b == after.constEnd();
        if (a.keyView() != b.keyView() || a.value() != b.value())
            return false;
        ++a;
        ++b;
    }
}

// Readings that reveal what is being listened to. All of them are gated by
// sources/media_titles, so new metadata readings join the list here instead of
// multiplying the same condition across every filter.
const QStringList mediaMetadataIds{"win_media_title", "win_media_artist", "win_media_album_art"};

// Use one policy for samples, the browser, sharing actions and cached values.
bool windowsReadingPermitted(const QString &id, const QJsonObject &options) {
    if (id.startsWith("win_opt_"))
        return OptionalWindows::permitted(id, options);
    if (id.startsWith("win_net_") && (id.endsWith("_wifi_signal") || id.endsWith("_ssid")) &&
        !options["wifi"].toBool())
        return false;
    if (id.startsWith("win_foreground_") && !options["foreground"].toBool())
        return false;
    if (id == "win_foreground_title" && !options["window_titles"].toBool())
        return false;
    if (id.startsWith("win_microphone_") && !options["microphone"].toBool())
        return false;
    if (id.startsWith("win_events_") && !options["events"].toBool())
        return false;
    if (id.startsWith("win_events_") && id.endsWith("_message") && !options["event_messages"].toBool())
        return false;
    if (id.startsWith("win_security_") && !options["security"].toBool())
        return false;
    if (id.startsWith("win_media_") && !options["media"].toBool())
        return false;
    if (mediaMetadataIds.contains(id) && !options["media_titles"].toBool())
        return false;
    if (id.startsWith("win_notifications_") && !options["notifications"].toBool())
        return false;
    if ((id == "win_notifications_title" || id == "win_notifications_body") &&
        !options["notification_contents"].toBool())
        return false;
    if ((id == "win_user" || id == "win_idle" || id == "win_locked" || id == "win_remote") &&
        !options["session"].toBool())
        return false;
    return true;
}

template <typename Row>
bool windowsBrowserRowAllowed(const Row &row, const QJsonObject &options, bool displays, bool ddc) {
    const auto id = row.value("id").toString();
    return (!id.startsWith("win_display_") || displays) && (!row.value("ddc").toBool() || ddc) &&
           windowsReadingPermitted(id, options);
}

} // namespace

bool Controller::startService() {
    if (server.isListening() || server.isStarting())
        return true;
    emit lanEndpointChanged();
    settings.setValue("service_enabled", true);
    connectionWaitingSince = QDateTime::currentMSecsSinceEpoch();
    scheduleSettingsFlush();
    if (!tlsReady) {
        serverStatus = "Preparing secure connection identity…";
        emit changed();
        return true;
    }
    const int configuredPort = settings.value("port", activePort).toInt();
    const int port = testMode && configuredPort == 0 ? 0 : qBound(1024, configuredPort, 65535);
    if (!testMode) {
        serverStatus = "Starting secure connection…";
        server.listenAsync(QHostAddress::Any, quint16(port));
        emit changed();
        return true;
    }
    const quint16 boundPort = server.listen(QHostAddress::LocalHost, quint16(port));
    if (!boundPort) {
        serverStatus = QString("Could not start on port %1: %2").arg(port).arg(server.errorString());
        log(serverStatus);
        emit changed();
        return false;
    }
    activePort = boundPort;
    if (configuredPort == 0) {
        // Publish the chosen loopback port to the isolated test profile only after bind succeeds.
        settings.setValue("port", int(boundPort));
        settings.sync();
    }
    serverStatus = QString("WebSocket server listening · TLS on port %1").arg(boundPort);
    discoveryStatus = "Test mode: loopback only; discovery and startup changes disabled";
    publishTimer.start();
    publishPolicy();
    log(serverStatus);
    emit changed();
    return true;
}

void Controller::stopService() {
    ++*commandEpoch;
    settings.setValue("service_enabled", false);
    scheduleSettingsFlush();
    publishTimer.stop();
    snapshotTimer.stop();
    ++snapshotEpoch;
    snapshotTasks.clear();
    snapshotPending = false;
    server.close();
    emit lanEndpointChanged();
    server.replaceSnapshot({});
    discovery.stop();
    clientCount = 0;
    serverStatus = "WebSocket server stopped · sensors still collecting";
    discoveryStatus = "Discovery stopped";
    log(serverStatus);
    emit changed();
    emit sensorsChanged();
}

bool Controller::restartService() {
    stopService();
    return startService();
}

void Controller::selectFiltered(bool enabled) {
    // Use the same device names, permissions and filters as the list, before folding.
    const auto filters = browserFilters();
    const auto rows = browserInputCache && browserInputCache->metadataRevision == catalogMetadataRevision &&
                              browserPolicyMatches(*browserInputCache, sourceOptions())
                          ? filterBrowserIndex(browserInputCache->index, filters).rows
                          : formatBrowser(browserInput(), filters, {});
    for (const auto &value : rows) {
        const auto row = value.toMap();
        if (row["header"].toBool() || row["controlOnly"].toBool() || row["automaticDiagnostic"].toBool())
            continue;
        const auto id = row["id"].toString();
        if (enabled) {
            selected.insert(id);
            restoreSharingScope(id);
        } else
            unshareReading(id);
    }
    persistSelection();
}

bool Controller::moduleEnabled(const QString &module) const {
    if (module == "what") return true;
    if (!Architecture::moduleAvailable(module))
        return false;
    if (module == "desktop")
        return desktop && desktop->enabled();
    if (module == "custom")
        return customSources && customSources->enabled();
    if (module == "voicemeeter")
        return settings.value("modules/voicemeeter/enabled", false).toBool();
    if (module == "beacn")
        return settings.value("modules/beacn/enabled", false).toBool();
    if (module == "wallpaper")
        return settings.value("modules/wallpaper/enabled", false).toBool();
    if (module == "obs" || module == "network")
        return settings.value("modules/" + module + "/enabled", false).toBool();
    if (module == "coretemp")
        return settings.value("modules/coretemp/enabled", false).toBool();
    if (module == "flux")
        return settings.value("modules/flux/enabled", false).toBool();
    if (module == "nvidia")
        return settings.value("modules/nvidia/enabled", false).toBool();
    if (module == "icue")
        return settings.value("modules/icue/enabled", false).toBool();
    if (module == "hwinfo")
        return settings.value("sources/hwinfo", true).toBool();
    if (module == "windows")
        return settings.value("modules/windows/enabled", true).toBool();
    return false;
}

bool Controller::readingModuleEnabled(const QJsonObject &row) const {
    if (row["source"] == "icue")
        return row["icueAutomation"].toBool() ? icueAutomationEnabled() : icueDirectEnabled();
    return moduleEnabled(row["source"].toString());
}

bool Controller::readingBrowserEnabled(const QJsonObject &row) const {
    return readingModuleEnabled(row) &&
           (row["source"] != "windows" || windowsBrowserRowAllowed(row, sourceOptions(), displaysEnabled(), ddcEnabled()));
}

void Controller::setModuleEnabled(const QString &module, bool enabled) {
    if (!Architecture::moduleAvailable(module))
        return;
    if (!enabled)
        wizardOfflineReadingIds.remove(module);
    if (module == "desktop") {
        desktop->setEnabled(enabled);
        return;
    }
    if (module == "haweb") {
        homeAssistantWeb->setEnabled(enabled);
        return;
    }
    if (!enabled && module != "what" && moduleEnabled(module)) {
        // A hidden or scrolling browser may defer its next frame. Drop the old
        // controls now, retaining the user's filters, folding and sharing choices.
        browserResultsReady = false;
        browserPending = true;
        browserModel.replace({});
        if (!haEntityLookup.isEmpty())
            requestHaEntity({});
        if (sensorTray)
            sensorTray->invalidatePickerCatalogue();
        emit browserLoadingChanged();
    }
    if (module == "custom") {
        customSources->setEnabled(enabled);
        return;
    }
    if (module == "voicemeeter") {
        saveVoicemeeter(enabled, settings.value("modules/voicemeeter/control", false).toBool(),
                        settings.value("modules/voicemeeter/cloud", false).toBool());
        return;
    }
    if (module == "beacn") {
        saveBeacn(enabled, settings.value("modules/beacn/control", false).toBool(),
                  settings.value("modules/beacn/cloud", false).toBool());
        return;
    }
    if (module == "wallpaper") {
        auto state = wallpaperState();
        saveWallpaper(enabled, state["control_enabled"].toBool(), state["share_path"].toBool(),
                      state["cloud"].toBool(), state["override"].toString());
        return;
    }
    if (module == "flux") {
        if (enabled == moduleEnabled("flux"))
            return;
        settings.setValue("modules/flux/enabled", enabled);
        scheduleSettingsFlush();
        configureFlux();
        configureFluxExtended();
        publishPolicy();
        return;
    }
    if (module == "obs" || module == "network") {
        if (enabled == moduleEnabled(module)) return;
        settings.setValue("modules/" + module + "/enabled", enabled);
        scheduleSettingsFlush();
        configureMonitor(module);
        browserPending = true;
        if (browserVisible && !browserInteracting) refreshBrowserAsync();
        publishPolicy();
        emit changed();
        emit sensorsChanged();
        return;
    }
    if (module == "coretemp") {
        ++coretempGeneration;
        settings.setValue("modules/coretemp/enabled", enabled);
        scheduleSettingsFlush();
        coretempClock.invalidate();
        coretempData = {{"connected", false}, {"status", enabled ? "Connecting…" : "Disabled"}};
        mergeReadings("coretemp", {});
        browserPending = true;
        if (browserVisible && !browserInteracting)
            refreshBrowserAsync();
        publishPolicy();
        emit changed();
        emit sensorsChanged();
        pollCoreTemp();
        return;
    }
    if (module == "nvidia") {
        ++nvidiaGeneration;
        if (!enabled)
            nvidiaJob.post([session = nvidiaSession] { session->reset(); });
        settings.setValue("modules/nvidia/enabled", enabled);
        scheduleSettingsFlush();
        nvidiaClock.invalidate();
        nvidiaData = {{"connected", false}, {"status", enabled ? "Connecting…" : "Disabled"}};
        mergeReadings("nvidia", {});
        browserPending = true;
        if (browserVisible && !browserInteracting)
            refreshBrowserAsync();
        publishPolicy();
        emit changed();
        emit sensorsChanged();
        log(enabled ? "NVIDIA module enabled" : "NVIDIA module disabled");
        pollNvidia();
        return;
    }

    if (module == "icue") {
        ++*localIcueEpoch;
        localIcueQueue.clear();
        ++*commandEpoch;
        settings.setValue("modules/icue/enabled", enabled);
        scheduleSettingsFlush();
        if (!enabled) {
            icueReset = true;
            acceptIcue({});
            resetIcueAutomation();
        } else {
            icueClock.invalidate();
            automationClock.invalidate();
            icueData = {};
            automationData = {};
            icueData["enabled"] = true;
            icueData["status"] = "Connecting to iCUE";
        }
        pollIcue();
        browserPending = true;
        if (browserVisible && !browserInteracting)
            refreshBrowserAsync();
        publishPolicy();
        emit changed();
        emit sensorsChanged();
        return;
    }
    if (module != "hwinfo" && module != "windows")
        return;
    ++*commandEpoch;
    settings.setValue(module == "hwinfo" ? "sources/hwinfo" : "modules/windows/enabled", enabled);
    if (module == "hwinfo") {
        latest = {};
        updateHwinfoTimer();
    }
    ++collectionGeneration;
    refreshWindowsJobs();
    if (module == "windows") {
        if (lighting)
            lighting->setEnabled(enabled && settings.value("modules/windows/lighting", false).toBool(),
                                 testMode);
        invalidateWindowsSamples();
        if (enabled && nativeWindow)
            audioMonitor.start(reinterpret_cast<HWND>(nativeWindow));
        else
            audioMonitor.stop();
        if (announcements)
            announcements->setPermitted(controlPermissions()["announcements"].toBool());
        if (richNotifications)
            richNotifications->setPermitted(controlPermissions()["notifications"].toBool());
    }
    if (!enabled) {
        QStringList unavailable;
        for (auto it = catalog.cbegin(); it != catalog.cend(); ++it)
            if (it.value().value("source") == module)
                unavailable.append(it.key());
        for (const auto &id : unavailable) {
            catalog[id]["available"] = false;
            catalog[id]["value"] = QJsonValue::Null;
        }
    }
    browserPending = true;
    if (browserVisible && !browserInteracting)
        refreshBrowserAsync();
    sample();
    publishPolicy();
    emit sensorsChanged();
    log(QString("%1 module %2; saved selections retained").arg(module, enabled ? "enabled" : "disabled"));
}

void Controller::setPollingInterval(const QString &module, int milliseconds) {
    if (module == "obs" || module == "network") {
        milliseconds = qBound(module == "obs" ? 500 : 2000, milliseconds, 60000);
        settings.setValue("modules/" + module + "/poll_ms",milliseconds);
        if (module == "obs") obs.setPollInterval(milliseconds);
        else networkPoll.setInterval(milliseconds);
    } else if (module == "coretemp") {
        milliseconds = qBound(500, milliseconds, 60000);
        settings.setValue("modules/coretemp/poll_ms", milliseconds);
        coretempTimer.setInterval(milliseconds);
    } else if (module == "nvidia") {
        milliseconds = qBound(500, milliseconds, 60000);
        settings.setValue("modules/nvidia/poll_ms", milliseconds);
        nvidiaTimer.setInterval(milliseconds);
    } else if (module == "windows") {
        milliseconds = qBound(500, milliseconds, 60000);
        settings.setValue("sample_seconds", milliseconds / 1000.0);
        sampleTimer.setInterval(milliseconds);
    } else if (module == "hwinfo") {
        milliseconds = qBound(100, milliseconds, 10000);
        settings.setValue("hwinfo_check_ms", milliseconds);
        hwinfoIntervalMs = milliseconds;
        hwinfoTimer.setInterval(milliseconds);
    } else
        return;
    scheduleSettingsFlush();
    emit changed();
    log(QString("%1 polling interval: %2 ms").arg(module).arg(milliseconds));
}

QJsonObject Controller::sourceOptions() const {
    QJsonObject options;
    for (const auto key :
         {"hwinfo", "session", "wifi", "auto_drives", "foreground", "window_titles", "microphone", "events",
          "event_messages", "media", "media_titles", "notifications", "notification_contents", "security"})
        options[key] =
            settings
                .value("sources/" + QString(key),
                       QString(key) == "hwinfo" || QString(key) == "session" ||
                           QString(key) == "wifi" || QString(key) == "auto_drives")
                .toBool();
    for (const auto &key : OptionalWindows::keys())
        options[key] = settings.value("sources/" + key, false).toBool();
    return options;
}

void Controller::setLicense(const QString &license) {
    if (!QStringList{"unknown", "free", "pro"}.contains(license))
        return;
    settings.setValue("license", license);
    scheduleSettingsFlush();
    emit changed();
    publish();
}

void Controller::saveSources(const QVariantMap &options) {
    if (options.contains("hwinfo"))
        setModuleEnabled("hwinfo", options.value("hwinfo").toBool());
    const auto valid = sourceOptions();
    if (options.contains("media") && !options.value("media").toBool())
        ++*commandEpoch;
    auto updated = valid;
    for (auto it = options.cbegin(); it != options.cend(); ++it)
        if (valid.contains(it.key())) {
            settings.setValue("sources/" + it.key(), it.value().toBool());
            updated[it.key()] = it.value().toBool();
        }
    ++collectionGeneration;
    QSet<QString> revoked;
    if (updated != valid) {
        for (auto it = catalog.cbegin(); it != catalog.cend(); ++it)
            if (it.value().value("source") == "windows" && !windowsReadingPermitted(it.key(), updated) &&
                windowsReadingPermitted(it.key(), valid))
                revoked.insert(it.key());
    }
    if (!revoked.isEmpty()) {
        // Revocation takes effect even during a scroll or when the browser is hidden.
        // Keep the saved choices, but require a fresh sample if access is restored.
        for (const auto &id : revoked) {
            catalog[id]["available"] = false;
            catalog[id]["value"] = QJsonValue::Null;
        }
        if (revoked.contains(haEntityLookup.value("reading").toString()))
            requestHaEntity({});
        browserResultsReady = false;
        browserModel.replace({});
        sensorTray->invalidatePickerCatalogue(revoked);
    }
    refreshWindowsJobs();
    scheduleSettingsFlush();
    browserPending = true;
    if (browserVisible && !browserInteracting)
        refreshBrowserAsync();
    sample();
    publishPolicy();
    emit sensorsChanged();
    log("Collection sources and privacy settings saved");
}

void Controller::saveAudioMeterInterval(int milliseconds) {
    settings.setValue("sources/audio_level_ms", qBound(200, milliseconds, 2000));
    scheduleSettingsFlush();
    sampleWindows();
    emit changed();
}

void Controller::invalidateWindowsSamples() {
    windowsClock.invalidate();
    windowsSlowClock.invalidate();
    mediaClock.invalidate();
    inventoryClock.invalidate();
    invalidatePowerState();
    displayClock.invalidate();
    invalidateDdc();
    displaySchedule.invalidate();
    displayExpiry.stop();
}

void Controller::refreshWindowsJobs() {
    // Only the worker accepting a job consumes its pending refresh.
    mediaSchedule.invalidate();
    inventorySchedule.invalidate();
    slowSchedule.invalidate();
}

void Controller::sampleWindowsJobs() {
    if (windowsSuspended || !moduleEnabled("windows")) {
        windowsJobsTimer.stop();
        return;
    }
    pollDisplays();
    const bool powerEnabled = controlPermissions()["power_plan"].toBool();
    // A stalled scan still wakes the job scheduler. Retire its previous result once.
    if (!powerInfo.isEmpty() && powerFreshUntil.hasExpired()) {
        powerInfo = {};
        publish();
    }
    if (powerEnabled && !powerJob.isRunning() && (!powerClock.isValid() || powerClock.elapsed() >= 10000)) {
        powerClock.restart();
        powerJob.onStatus = [this](QString error) { workerStatus("Power plans", error); };
        powerJob.submit([read = testPowerState] { return read ? read() : WindowsCommands::powerState(); },
                        [this, deadline = QDeadlineTimer(30000, Qt::PreciseTimer)](QJsonObject info) {
                            // Only one scan can run. Invalidation during it requests a replacement.
                            if (!powerClock.isValid() || deadline.hasExpired() ||
                                !controlPermissions()["power_plan"].toBool())
                                return;
                            powerFreshUntil = deadline;
                            powerInfo = std::move(info);
                            publish();
                        });
    }
    const auto generation = collectionGeneration;
    const auto options = sourceOptions();
    if (!mediaJob.isRunning() &&
        (!mediaSchedule.isValid() || mediaSchedule.elapsed() >= 15000)) {
        mediaSchedule.restart();
        const bool enabled = options["media"].toBool() && !testMode;
        const bool titles = options["media_titles"].toBool();
        mediaJob.onStatus = [this](QString error) { workerStatus("Media sessions", error); };
        mediaJob.submit([enabled, titles] { return enabled ? readMediaSessions(titles) : QJsonArray{}; },
                        [this, generation, started = mediaSchedule](QJsonArray rows) {
                            if (generation != collectionGeneration) {
                                mediaSchedule.invalidate();
                                return;
                            }
                            mediaClock = started;
                            mergeReadings("windows", rows, 7);
                            publish();
                            emit changed();
                            emit sensorsChanged();
                        });
    }
    if ((!inventorySchedule.isValid() || inventorySchedule.elapsed() >= 10000) && !inventoryJob.isRunning()) {
        inventorySchedule.restart();
        auto opts = options;
        opts["_inventory_only"] = true;
        QJsonArray configured;
        for (const auto &id : configuredReadingIds())
            if (id.startsWith("win_disk_") && catalog.contains(id))
                configured.append(QJsonObject{{"id", id}, {"group", catalog.value(id).value("group")}});
        inventoryJob.submit([collector = inventory, opts, configured] {
                                return collector->collect(opts, configured);
                            },
                            [this, generation, started = inventorySchedule](QJsonArray rows) {
                                if (generation != collectionGeneration) {
                                    inventorySchedule.invalidate();
                                    return;
                                }
                                inventoryClock = started;
                                mergeReadings("windows", rows, 3);
                                publish();
                                emit sensorsChanged();
                            });
    }
    if ((!slowSchedule.isValid() || slowSchedule.elapsed() >= 10000) && !slowJob.isRunning()) {
        auto slow = options;
        slow["_slow_only"] = true;
        slow["refresh_slow"] = !slowSchedule.isValid();
        slowSchedule.restart();
        slowJob.submit([collector = slowWindows, slow] { return collector->collect(slow); },
                       [this, generation, started = slowSchedule](QJsonArray rows) {
                           if (generation != collectionGeneration) {
                               slowSchedule.invalidate();
                               return;
                           }
                           for (auto value : rows) {
                               const auto row = value.toObject();
                               if (row["id"] == "win_notifications_status" &&
                                   catalog.value("win_notifications_status")["value"] != row["value"])
                                   log("Notifications: " + row["value"].toString());
                           }
                           windowsSlowClock = started;
                           mergeReadings("windows", rows, 2);
                           publish();
                           emit changed();
                           emit sensorsChanged();
                       });
    }
    // Wake at the earliest source deadline. Only retry overdue busy workers once a second.
    const auto remaining = [](const QElapsedTimer &clock, int period) {
        const auto elapsed = clock.isValid() ? clock.elapsed() : period;
        return elapsed >= period ? 1000 : period - int(elapsed);
    };
    int next = qMin(remaining(inventorySchedule, 10000), remaining(mediaSchedule, 15000));
    if (powerEnabled)
        next = qMin(next, remaining(powerClock, 10000));
    next = qMin(next, remaining(slowSchedule, 10000));
    if (displaysEnabled())
        next = qMin(next, remaining(displaySchedule, 10000));
    if (!testMode || sampleTimer.isActive())
        windowsJobsTimer.start(next);
}

void Controller::sampleWindows() {
    auto fast = sourceOptions();
    optionalWindows->configure(fast, moduleEnabled("windows"), testMode,
                               settings.value("sources/audio_level_ms", 500).toInt());
    sampleWindowsJobs();
    sampleFastWindows(std::move(fast));
}

void Controller::sampleFastWindows(QJsonObject fast) {
    if (windowsSuspended || !moduleEnabled("windows")) {
        windowsRefreshPending = false;
        return;
    }
    if (windowsJob.isRunning()) {
        // Ordinary polling ticks can be skipped. A device, session or settings
        // change invalidates the in-flight result and needs a replacement.
        windowsRefreshPending = windowsJobGeneration != collectionGeneration;
        return;
    }
    windowsRefreshPending = false;
    const auto generation = collectionGeneration;
    windowsJobGeneration = generation;
    const auto eventsAtStart = eventCounter;
    fast["_fast_only"] = true;
    struct FastWindowsResult {
        QJsonArray readings;
        QString wifiIssue;
        bool networkSnapshotComplete;
    };
    windowsJob.submit([collector = windows, fast, fake = testFastWindows] {
                          if (fake)
                              return FastWindowsResult{fake(fast), {}, false};
                          auto rows = collector->collect(fast);
                          return FastWindowsResult{std::move(rows), collector->wifiIssue(),
                                                   collector->networkSnapshotComplete()};
                      },
                      [this, generation, eventsAtStart, started = sampleStart()](FastWindowsResult result) {
                          if (generation != collectionGeneration)
                              return;
                          windowsClock = started;
                          // An expired network snapshot must not prune current adapter metadata.
                          if (!collectionReadingFresh(started.elapsed(), 30000)) {
                              publish();
                              emit changed();
                              emit sensorsChanged();
                              return;
                          }
                          auto rows = std::move(result.readings);
                          if (wifiIssue != result.wifiIssue) {
                              wifiIssue = result.wifiIssue;
                              log(wifiIssue.isEmpty() ? "Wi-Fi access warning cleared" : wifiIssue);
                          }
                          for (qsizetype i = 0; i < rows.size(); ++i) {
                              const auto id = rows[i].toObject()["id"].toString();
                              if (eventVersions.value(id) > eventsAtStart)
                                  rows[i] = catalog.value(id);
                          }
                          if (rows.isEmpty())
                              windowsClock.invalidate();
                          else {
                              mergeReadings("windows", rows, 1);
                              if (result.networkSnapshotComplete)
                                  pruneMissingNetworkReadings();
                          }
                          publish();
                          emit changed();
                          emit sensorsChanged();
                      });
}

void Controller::mergeReadings(const QString &source, const QJsonArray &rows, int scope) {
    applyReadingsUpdate(source, prepareReadingsUpdate(source, scope)(rows), scope);
}

std::function<Controller::ReadingsUpdate(const QJsonArray &)>
Controller::prepareReadingsUpdate(const QString &source, int scope) {
    if (catalogSourceIndexSize != catalog.size()) {
        reportedReadingIds.clear();
        unconfirmedReadingIds.clear();
        historicalReadingIds.clear();
        wizardOfflineReadingIds.clear();
        missingNetworkReadings.clear();
        networkRetirementCandidates.clear();
        networkSelectionChecked = false;
        for (auto it = catalog.cbegin(); it != catalog.cend(); ++it) {
            const auto &row = it.value();
            const auto source = row.value("source").toString();
            if (row.value("available").toBool() || (!row.value("value").isNull() && row.contains("value")))
                reportedReadingIds[source].insert(it.key());
            else
                unconfirmedReadingIds[source][readingScope(source, it.key(), row)].insert(it.key());
        }
        catalogSourceIndexSize = catalog.size();
    }
    const auto sourceIds = reportedReadingIds.value(source);
    const auto before = catalog;
    const bool autoDrives = settings.value("sources/auto_drives", true).toBool();
    // All captures own their data. This closure also runs on the HWiNFO worker.
    return [source, scope, before, sourceIds, autoDrives](const QJsonArray &rows) {
        ReadingsUpdate update{before, before, sourceIds};
        update.hasReadings = !rows.isEmpty();
        auto &catalog = update.after;
        QSet<QString> incoming;
        QMap<int, QPair<int, QString>> hardware;
        for (const auto &value : rows) {
            const auto row = value.toObject();
            const auto id = row.value("id").toString();
            incoming.insert(id);
            if (source != "hwinfo" || id.isEmpty()) continue;
            const int rank = hardwareSuggestion(row["name"].toString(), row["unit"].toString());
            if (rank < 0) continue;
            const auto candidate = qMakePair(rank + (row["value"].isDouble() ? 0 : 100), id);
            const auto previous = hardware.constFind(rank / 10);
            if (previous == hardware.cend() || candidate < previous.value()) hardware[rank / 10] = candidate;
        }
        for (const auto &candidate : std::as_const(hardware))
            update.recommended.insert(candidate.second);
        for (const auto &id : sourceIds) {
            if (incoming.contains(id))
                continue;
            const auto previous = catalog.value(id);
            if (previous.value("source") == source && (scope == 0 || scope == readingScope(source, id, previous))) {
                update.sourceIds.remove(id);
                update.disappeared.insert(id);
                if (previous.value("available").toBool())
                    catalog[id]["available"] = false;
                if (!previous.value("value").isNull())
                    catalog[id]["value"] = QJsonValue::Null;
            }
        }
        for (const auto &value : rows) {
            auto row = value.toObject();
            const auto id = row["id"].toString();
            if (id.isEmpty())
                continue;
            normaliseReadingMetadata(row, id);
            row["source"] = source;
            if (source == "hwinfo") {
                row["kind"] = "number";
                row["available"] = !row["value"].isNull();
                row["state_class"] = "measurement";
                row["recommended"] = update.recommended.contains(id);
            }
            if (!catalog.contains(id)) {
                update.inserted.insert(id);
                if (id.startsWith("win_disk_") && (id.endsWith("_connected") || id.endsWith("_percent")) && autoDrives)
                    update.autoSelected.insert(id);
            } else if (!update.metadataChanged) {
                const auto previous = catalog.value(id);
                update.metadataChanged = !sameReadingMetadata(previous, row);
            }
            catalog[id] = row;
            if (!update.sourceIds.contains(id)) {
                update.appeared.insert(id);
                update.sourceIds.insert(id);
            }
            if (row["recommended"].toBool())
                update.recommended.insert(id);
        }
        return update;
    };
}

QSet<QString> Controller::configuredReadingIds(bool includeSelection) const {
    auto ids = favourites;
    if (includeSelection)
        ids.unite(selected);
    for (auto it = publishingPolicies.constBegin(); it != publishingPolicies.constEnd(); ++it) {
        // A saved sharing rule can be restored without keeping a dead adapter
        // in the active catalogue. Local bindings below still take precedence.
        if (!includeSelection && selected.contains(it.key()))
            continue;
        const auto policy = it.value().toObject();
        // A disabled network reading keeps its sharing policy in settings even
        // after its adapter disappears and we retire its display metadata.
        if (it.key().startsWith("win_net_") && policy.value("scope").toInt(1) == 0
            && !policy.value("high").toBool() && policy.value("decimals").toInt(-1) == -1
            && !policy.contains("intervalMs") && !policy.contains("maxWaitMs") && !policy.contains("threshold"))
            continue;
        ids.insert(it.key());
    }
    for (const auto &item : sensorTray->entries()) {
        const auto row = item.toMap();
        ids.insert(row.value("sensor", row.value("id")).toString());
    }
    for (const auto &item : sensorTray->taskbarIcons()->entries())
        ids.insert(item.toMap().value("sensor").toString());
    ids.unite(desktop->homeAssistant()->localReadingIds());
    for (const auto &home : settings.value("desktop/local_origins").toMap())
        for (const auto &binding : home.toMap())
            ids.insert(binding.toMap().value("local_reading_id").toString());
    return ids;
}

void Controller::pruneMissingNetworkReadings() {
    if (!networkSelectionChecked) {
        // The index may have been built before settings were restored. An import
        // or a previously retired adapter can have a selection but no cache row.
        for (const auto &id : std::as_const(selected))
            if (id.startsWith("win_net_") && !catalog.contains(id))
                missingNetworkReadings.insert(id);
        networkSelectionChecked = true;
        networkPrunePending = !missingNetworkReadings.isEmpty();
    }
    if (!networkPrunePending && networkRetirementCandidates.isEmpty())
        return;
    networkPrunePending = false;
    const auto previousCandidates = std::exchange(networkRetirementCandidates, {});
    if (missingNetworkReadings.isEmpty())
        return;
    const auto pinned = configuredReadingIds(false);
    const auto live = reportedReadingIds.value("windows");
    const bool indexValid = catalogSourceIndexSize == catalog.size();
    const auto previousSize = catalog.size();
    const auto previousSelection = selected.size();
    for (auto it = missingNetworkReadings.begin(); it != missingNetworkReadings.end();) {
        // A disconnected interface still reports "connected = false". WLAN
        // details can also disappear independently of the adapter itself.
        const auto adapter = it->section('_', 0, 2);
        if (pinned.contains(*it) || live.contains(adapter + "_connected") ||
            live.contains(adapter + "_ssid") || live.contains(adapter + "_wifi_signal")) {
            ++it;
            continue;
        }
        if (selected.contains(*it)) {
            // Require two complete samples so a single transient omission
            // cannot withdraw a shared reading from Home Assistant.
            if (!previousCandidates.contains(*it)) {
                networkRetirementCandidates.insert(*it);
                ++it;
                continue;
            }
            selected.remove(*it);
            dormantNetworkSelection.insert(*it);
        }
        catalog.remove(*it);
        it = missingNetworkReadings.erase(it);
    }
    if (previousSize != catalog.size()) {
        if (indexValid)
            catalogSourceIndexSize = catalog.size();
        scheduleCatalogPersistence();
    }
    if (selected.size() != previousSelection) {
        log(QString("Retired %1 shared readings for missing network adapters")
                .arg(previousSelection - selected.size()));
        publishPolicy();
    }
}

void Controller::applyReadingsUpdate(const QString &source, const ReadingsUpdate &update, int scope) {
    const bool indexValid = catalogSourceIndexSize == catalog.size();
    const auto &sourceIds = update.sourceIds;
    auto disappeared = update.disappeared;
    auto cached = unconfirmedReadingIds.find(source);
    if (update.hasReadings && cached != unconfirmedReadingIds.end()) {
        QSet<QString> checked;
        if (scope == 0) {
            for (const auto &ids : std::as_const(cached.value()))
                checked.unite(ids);
            unconfirmedReadingIds.erase(cached);
        } else {
            checked = cached->take(scope);
            if (cached->isEmpty())
                unconfirmedReadingIds.erase(cached);
        }
        disappeared.unite(checked - sourceIds);
    }
    for (const auto &id : std::as_const(disappeared)) {
        if (source == "windows" && id.startsWith("win_net_")) {
            missingNetworkReadings.insert(id);
            networkPrunePending = true;
        } else
            historicalReadingIds.insert(id);
    }
    historicalReadingIds.subtract(update.appeared);
    // A transient empty hardware poll is not a replacement device. Keep just
    // the IDs lost at that poll, never older historical rows. iCUE Automation
    // reports independently of the direct hardware collector (scope 5).
    if (scope == 0 || (source == "icue" && scope == 5)) {
        const bool disconnected = !update.hasReadings &&
            (source == "icue" ? icueDirectEnabled()
                              : (source == "hwinfo" || source == "nvidia" || source == "coretemp") && moduleEnabled(source));
        if (!disconnected)
            wizardOfflineReadingIds.remove(source);
        else if (!update.disappeared.isEmpty())
            wizardOfflineReadingIds.insert(source, update.disappeared);
    }
    if (source == "windows") {
        missingNetworkReadings.subtract(update.appeared);
        networkRetirementCandidates.subtract(update.appeared);
        if (!dormantNetworkSelection.isEmpty()) {
            for (const auto &id : update.appeared)
                if (dormantNetworkSelection.remove(id))
                    selected.insert(id);
        }
    }
    catalog.applyChanges(update.before, update.after);
    bool pruned = false;
    if (!disappeared.isEmpty() && historicalReadingIds.size() > historicalCacheSize) {
        const auto pinned = configuredReadingIds();
        for (auto it = historicalReadingIds.begin();
             it != historicalReadingIds.end() && historicalReadingIds.size() > historicalCacheSize;) {
            if (pinned.contains(*it)) {
                ++it;
            } else {
                catalog.remove(*it);
                it = historicalReadingIds.erase(it);
                pruned = true;
            }
        }
    }
    reportedReadingIds[source] = sourceIds;
    if (indexValid)
        catalogSourceIndexSize = catalog.size();
    // An imported or previously pruned drive can already have an explicit
    // sharing policy. Rediscovery must not re-enable a deselected reading.
    for (const auto &id : update.autoSelected)
        if (sourceIds.contains(id) && !publishingPolicies.contains(id))
            selected.insert(id);
    const QString selectionKey = source == "beacn"      ? "beacn_selection_initialized"
                                 : source == "voicemeeter" ? "voicemeeter_selection_initialized"
                                 : source == "custom"   ? "custom_selection_initialized"
                                 : source == "obs" ? "obs_selection_initialized"
                                 : source == "network" ? "network_selection_initialized"
                                 : source == "coretemp" ? "coretemp_selection_initialized"
                                 : source == "flux"     ? "flux_selection_initialized"
                                 : source == "nvidia"   ? "nvidia_selection_initialized"
                                 : source == "icue"   ? (scope == 4 ? "icue_automation_selection_initialized"
                                                                    : "icue_selection_initialized")
                                 : source == "hwinfo" ? "selection_initialized"
                                                      : "windows_selection_initialized";
    const bool initialize =
        (source != "windows" || scope == 0 || scope == 1) && !settings.value(selectionKey, false).toBool() &&
        !settings.value("sensor_selection_restored", false).toBool();
    if (initialize && update.hasReadings) {
        selected.unite(update.recommended & sourceIds);
        settings.setValue(selectionKey, true);
        saveReadingSelection();
    }
    if (update.metadataChanged || !update.inserted.isEmpty() || pruned) {
        saveReadingSelection();
        scheduleCatalogPersistence();
    }
}

void Controller::scheduleCatalogPersistence() {
    ++catalogMetadataRevision;
    // While labels, groups or IDs are changing, keep the last frame visible
    // but do not let it initiate actions for the replacement catalogue.
    browserResultsReady = false;
    browserPending = true;
    if (sensorTray && sensorTray->isPickerActive())
        sensorTray->invalidatePickerCatalogue();
    emit browserLoadingChanged();
    metadataPending = true;
    if (!metadataTimer.isActive())
        metadataTimer.start();
}

void Controller::restoreCatalog() {
    QFile cache(settings.fileName() + ".catalog.jsonl");
    QJsonArray saved;
    bool valid = false;
    if (cache.open(QIODevice::ReadOnly)) {
        QSet<QString> ids;
        const auto header = QJsonDocument::fromJson(cache.readLine()).object();
        const auto expected = header.value("count").toInteger(-1);
        valid = header.value("version").toInt() == 1 && expected >= 0;
        while (valid && !cache.atEnd()) {
            const auto row = QJsonDocument::fromJson(cache.readLine()).object();
            const auto id = row.value("id").toString();
            valid = !id.isEmpty() && !ids.contains(id) && saved.size() < expected;
            if (valid) {
                ids.insert(id);
                saved.append(row);
            }
        }
        valid = valid && cache.error() == QFileDevice::NoError && saved.size() == expected;
        if (!valid)
            log("Ignoring incomplete or invalid local sensor catalogue cache.");
    }
    if (!valid)
        saved = QJsonDocument::fromJson(settings.value("catalog").toByteArray()).array();
    for (const auto &value : saved) {
        auto row = value.toObject();
        const auto id = row.value("id").toString();
        if (id.isEmpty())
            continue;
        normaliseReadingMetadata(row, id);
        row["value"] = QJsonValue::Null;
        row["available"] = false;
        catalog.insert(id, row);
    }
    if (settings.contains("catalog"))
        scheduleCatalogPersistence();
}

void Controller::persistCatalog() {
    if (!metadataPending)
        return;
    if (metadataJob.isRunning()) {
        metadataTimer.start();
        return;
    }
    metadataPending = false;
    const auto rows = catalog;
    const auto path = settings.fileName() + ".catalog.jsonl";
    metadataJob.submit(
        [rows, path] {
            QSaveFile output(path);
            if (!output.open(QIODevice::WriteOnly))
                return false;
            const auto writeRecord = [&](const QJsonObject &record) {
                const auto line = QJsonDocument(record).toJson(QJsonDocument::Compact) + '\n';
                return output.write(line) == line.size();
            };
            if (!writeRecord({{"version", 1}, {"count", rows.size()}}))
                return false;
            for (auto it = rows.cbegin(); it != rows.cend(); ++it) {
                auto row = it.value();
                row["id"] = it.key();
                row.remove("value");
                row.remove("available");
                if (!writeRecord(row))
                    return false;
            }
            return output.commit();
        },
        [this](bool ok) {
            if (!ok)
                log("Could not persist sensor catalogue");
            else if (settings.contains("catalog")) {
                // Keep the legacy copy until its standalone replacement is committed.
                settings.remove("catalog");
                scheduleSettingsFlush();
            }
            if (metadataPending)
                metadataTimer.start();
        });
}

QJsonArray Controller::allReadings(const QSet<QString> *ids) const {
    return captureReadings(ids)();
}

bool Controller::collectionReadingFresh(qint64 ageMs, int minimumMs) const {
    return ageMs >= 0 && ageMs < qMax(minimumMs, sampleTimer.interval() * 3);
}

bool Controller::windowsHealthy() const {
    return moduleEnabled("windows") && windowsClock.isValid() && collectionReadingFresh(windowsClock.elapsed(), 30000);
}

std::function<QJsonArray()> Controller::captureReadings(const QSet<QString> *ids) const {
    // Capture implicitly shared data and scalar state only. Worker code never reads this.
    const auto rows = catalog;
    const bool subset = ids != nullptr;
    const auto wanted = ids ? *ids : QSet<QString>{};
    const auto options = sourceOptions();
    const bool optionalEnabled = moduleEnabled("windows");
    const auto fresh = [](const QElapsedTimer &clock, int maximumMs) {
        return clock.isValid() && clock.elapsed() < maximumMs;
    };
    const bool windowsReady = windowsHealthy();
    const bool hwinfoReady = healthy(), hwinfoValid = latest.valid;
    const auto hwinfoStatus = latest.status;
    const bool automationReady = icueAutomationState()["connected"].toBool();
    const bool directReady = icueDirectHealthy();
    const bool beacnEnabled = moduleEnabled("beacn"), beacnReady = beacnData.value("ready").toBool();
    const bool beacnDriver = beacnData.value("driver_connected", beacnData.value("connected")).toBool();
    const bool beacnAudio = beacnData.value("audio_mode").toBool();
    const bool obsEnabled = moduleEnabled("obs");
    const bool obsReady = obsHealthy();
    const bool networkEnabled = moduleEnabled("network");
    const bool networkReady = networkEnabled && networkSampleFresh();
    const bool coretempReady = coretempHealthy(), nvidiaReady = nvidiaHealthy();
    const bool fluxReady = fluxConnected(), fluxExtras = fluxExtended();
    const bool voicemeeterReady = voicemeeterHealthy();
    const bool customReady = moduleEnabled("custom");
    const bool storageReady = optionalEnabled && fresh(inventoryClock, 30000);
    const bool mediaReady = optionalEnabled && fresh(mediaClock, 45000);
    const bool slowReady = optionalEnabled && fresh(windowsSlowClock, 120000);
    const bool displaysReady = this->displaysReady();
    const bool monitorFresh = ddcReady();
    QJsonArray appReadings;
    appendCoreReadings(appReadings, ids);
    auto add = [&](QString id, QString name, QJsonValue value, QString kind, QString unit = "") {
        if (ids && !ids->contains("app_" + id))
            return;
        appReadings.append(QJsonObject{{"id", "app_" + id},
                                       {"source", "windows"},
                                       {"group", "App health"},
                                       {"name", name},
                                       {"value", value},
                                       {"available", !value.isNull()},
                                       {"kind", kind},
                                       {"unit", unit},
                                       {"type", 0},
                                       {"recommended", false},
                                       {"state_class", kind == "number" ? "measurement" : ""}});
    };
    add("clients", "Home Assistant connections", int(clientCount), "number");
    add("reconnections", "Repeat connections since app start", double(repeatConnections),
        "number");
    add("last_transmission", "Last snapshot sent",
        lastTransmission.isValid() ? QJsonValue(lastTransmission.toString(Qt::ISODateWithMs))
                                   : QJsonValue(QJsonValue::Null),
        "timestamp");
    add("hwinfo_enabled", "HWiNFO enabled", options["hwinfo"], "binary");
    add("hwinfo_healthy", "HWiNFO healthy",
        options["hwinfo"].toBool() ? QJsonValue(healthy()) : QJsonValue(QJsonValue::Null), "binary");
    add("windows_healthy", "Windows collection healthy", windowsReady, "binary");
    add("display_on", "Console display on", optionalEnabled ? displayState : QJsonValue(QJsonValue::Null),
        "binary");
    return [=] {
        QJsonArray result;
        // Preserve the public catalogue order independently of snapshot storage pages.
        // Sorting happens on the worker, not on the GUI thread.
        QStringList orderedIds;
        if (subset)
            orderedIds = wanted.values();
        else {
            orderedIds.reserve(rows.size());
            for (auto it = rows.cbegin(); it != rows.cend(); ++it)
                orderedIds.append(it.key());
        }
        std::sort(orderedIds.begin(), orderedIds.end());
        for (const auto &id : orderedIds) {
            const auto it = rows.constFind(id);
            if (it == rows.cend())
                continue;
            auto row = it.value();
            const QString source = row.value("source").toString();
            bool allowed = true;
            if (source == "beacn")
                allowed = beacnEnabled && (id == "beacn_ready" ||
                                           (beacnAudio && (id.startsWith("beacn_saved_")
                                                        || id.startsWith("beacn_observed_default_"))) ||
                                           (id == "beacn_sample_rate" ? beacnDriver : beacnReady));
            else if (source == "voicemeeter")
                allowed = voicemeeterReady;
            else if (source == "obs") {
                if (id == "obs_connected" && obsEnabled) row["value"] = obsReady;
                allowed = id == "obs_connected" ? obsEnabled : obsReady;
            } else if (source == "network")
                allowed = networkReady || (networkEnabled && row.value("group") == "Host check");
            else if (source == "coretemp")
                allowed = coretempReady;
            else if (source == "flux") {
                if (id.endsWith("_target") && !fluxExtras)
                    continue;
                allowed = id.endsWith("_target") || fluxReady;
            }
            else if (source == "nvidia")
                allowed = nvidiaReady;
            else if (source == "custom")
                allowed = customReady;
            else if (source == "hwinfo")
                allowed = hwinfoReady;
            else if (source == "icue")
                allowed = row.value("icueAutomation").toBool() ? automationReady : directReady;
            else {
                const bool slow = id.startsWith("win_security_") || id.startsWith("win_events_") ||
                                  id.startsWith("win_notifications_");
                const bool storage = id.startsWith("win_disk_");
                allowed = storage ? storageReady : slow ? slowReady : windowsReady;
                if (id.startsWith("win_opt_"))
                    allowed = optionalEnabled;
                if (id.startsWith("win_display_"))
                    allowed = displaysReady && (!row.value("ddc").toBool() || monitorFresh);
                if (id.startsWith("win_media_"))
                    allowed = mediaReady;
                allowed = allowed && windowsReadingPermitted(id, options);
            }
            const bool available = allowed && row.value("available").toBool();
            if (row.value("available") != QJsonValue(available))
                row["available"] = available;
            if (!row.value("available").toBool()) {
                if (!row.value("value").isNull())
                    row["value"] = QJsonValue::Null;
                if (source == "hwinfo") {
                    row["unavailable_reason"] =
                        !options["hwinfo"].toBool() ? "HWiNFO source disabled"
                        : !hwinfoValid              ? hwinfoStatus
                        : !hwinfoReady
                            ? "HWiNFO timestamp is stale"
                            : "Reading absent from current HWiNFO output or its value is non-finite";
                }
            }
            result.append(row);
        }
        for (const auto &row : appReadings)
            result.append(row);
        return result;
    };
}

QVariantMap Controller::browserFilters() const {
    if (currentBrowserFilters)
        return *currentBrowserFilters;
    QVariantMap result{{"query", QString{}},
                       {"source", settings.value("browser/source", "all").toString()},
                       {"selected", settings.value("browser/selected", false).toBool()},
                       {"unshared", settings.value("browser/unshared", false).toBool()},
                       {"favourites", settings.value("browser/favourites", false).toBool()}};
    if (result["source"].toString().isEmpty())
        result["source"] = "all";
    return result;
}

QVariantList Controller::browser() const {
    const auto rows = browserInput();
    QSet<QString> categories;
    for (const auto &value : rows) {
        const auto row = value.toMap();
        categories.insert(
            row.value("categoryKey", row["source"].toString() + " / " + row["group"].toString()).toString());
    }
    return formatBrowser(rows, browserFilters(), browserFolding.closed(categories));
}

bool Controller::browserPolicyMatches(const CachedBrowserInput &input, const QJsonObject &options) const {
    return input.publishingRevision == browserPublishingRevision &&
           input.permissionsRevision == snapshotEpoch && input.policyGeneration == collectionGeneration &&
           input.selected == selected && input.favourites == favourites && input.options == options;
}

// Prepare the expensive diff off-thread; apply it only if the user's filters and permissions
// still match. Sensor values may advance meanwhile without invalidating the whole result.
void Controller::refreshBrowserAsync() {
    const auto generation = browserGeneration;
    const auto filters = browserFilters();
    const auto folding = browserFolding;
    const auto chosen = selected;
    const auto stars = favourites;
    const auto options = sourceOptions();
    const auto policyGeneration = collectionGeneration;
    const auto metadataRevision = catalogMetadataRevision;
    const auto permissionsRevision = snapshotEpoch;
    const auto publishingRevision = browserPublishingRevision;
    // Refilter the latest prepared catalogue immediately. A normal background
    // refresh follows to pick up newer values. Permissions and metadata must match.
    const bool reuseInput = !browserResultsReady && browserInputCache &&
                            browserInputCache->metadataRevision == metadataRevision &&
                            browserPolicyMatches(*browserInputCache, options);
    // Interactive searches must never queue behind catalogue collection/formatting.
    auto &worker = reuseInput ? browserSearchJob : browserJob;
    if (worker.isRunning())
        return;
    browserPending = false;
    const auto cached = reuseInput ? browserInputCache : nullptr;
    const auto input = cached ? std::function<BrowserInput()>{} : captureBrowserInput();
    const auto previous = browserModel.snapshot();
    const auto modelRevision = browserModel.generation();

    struct BrowserUpdate {
        BrowserModel::Prepared model;
        BrowserModel::Categories grouped;
        QList<int> visibleRows;
        QSet<QString> categories;
        QSet<QString> closed;
        QVariantList previous;
        std::shared_ptr<const CachedBrowserInput> input;
    };

    worker.submit(
        [input, cached, filters, folding, previous, modelRevision, chosen, stars, options, policyGeneration,
         metadataRevision, permissionsRevision, publishingRevision] {
            auto prepared = cached;
            if (!prepared) {
                const auto fresh = input();
                prepared = std::make_shared<const CachedBrowserInput>(
                    CachedBrowserInput{indexBrowserRows(fresh.rows), fresh.categoryReadings, chosen, stars,
                                       options, policyGeneration, metadataRevision, permissionsRevision,
                                       publishingRevision});
            }
            QSet<QString> categories;
            for (const auto &group : prepared->index.grouped.groups)
                categories.insert(group.name);
            auto closed = folding.closed(categories);
            auto grouped = filterBrowserIndex(prepared->index, filters);
            auto visible = BrowserModel::visibleCategoryRows(grouped, closed);
            const auto next = BrowserModel::categorySnapshot(grouped, visible, closed);
            auto diff = BrowserModel::prepare(previous, next, modelRevision);
            return BrowserUpdate{
                std::move(diff),   std::move(grouped),         std::move(visible), std::move(categories),
                std::move(closed), previous, std::move(prepared)};
        },
        [this, generation, usedCache = bool(cached), filters, folding,
         policyGeneration, metadataRevision](BrowserUpdate update) {
            const bool inputCurrent = metadataRevision == catalogMetadataRevision &&
                                      browserPolicyMatches(*update.input, sourceOptions());
            if (!usedCache && inputCurrent)
                browserInputCache.swap(update.input);
            if (!browserVisible || browserInteracting || filters != browserFilters() ||
                folding != browserFolding || !inputCurrent ||
                update.model.revision != browserModel.generation()) {
                browserPending = true;
                // Apply the latest click as soon as an obsolete job finishes.
                if (browserVisible && !browserInteracting)
                    QTimer::singleShot(0, this, &Controller::refreshBrowserAsync);
            } else {
                browserCategories.swap(update.categories);
                browserCategoriesPolicy = policyGeneration;
                browserModel.apply(update.model);
                browserModel.swapCategories(update.grouped, update.visibleRows, update.closed);
                browserResultsReady = true;
                // New sensor values must not starve an otherwise valid completed frame.
                browserPending = usedCache || generation != browserGeneration;
            }
            emit browserLoadingChanged();
            // Free thousands of old or discarded row maps away from the GUI.
            browserJob.post([update = std::move(update)] {});
        });
    emit browserLoadingChanged();
}

QVariantList Controller::browserInput() const {
    return captureBrowserInput()().rows;
}

// Copy the inputs before returning the closure. A worker may execute it after this
// Controller is gone, so the closure must never implicitly capture or dereference this.
std::function<Controller::BrowserInput()> Controller::captureBrowserInput(bool readingsOnly) const {
    const auto buildReadings = captureReadings();
    const auto policies = publishingPolicies;
    const auto selected = this->selected;
    const auto favourites = this->favourites;
    const auto flux = !readingsOnly && fluxExtended() ? fluxActions() : QVariantList{};
    const bool fluxLocal = !flux.isEmpty() && fluxPermitted("local_control") && fluxControlsAvailable();
    const bool fluxHa = !flux.isEmpty() && fluxPermitted("ha_control");
    const bool fluxCloud = fluxHa && fluxPermitted("cloud_control");
    const auto options = sourceOptions();
    QSet<QString> sources;
    for (auto source : {"what", "windows", "hwinfo", "nvidia", "obs", "network", "coretemp", "flux", "beacn", "voicemeeter", "wallpaper", "custom"})
        if (moduleEnabled(source))
            sources.insert(source);
    const auto wallpaper = wallpaperState();
    const auto custom = customSources ? customSources->shared() : QJsonObject{};
    const auto beacn = beacnState();
    const auto icue = icueData;
    const bool direct = icueDirectEnabled();
    const bool available = icueDirectHealthy();
    const auto automation = icueAutomationState();
    const bool displaysEnabled = this->displaysEnabled();
    const bool displaysReady = this->displaysReady();
    const bool displayAllowed = displaysEnabled && settings.value("controls/displays", false).toBool();
    const auto displayInfo = this->displayInfo;
    const bool ddc = ddcEnabled();
    const auto monitorValues = ddcReady() ? ddcValues : QJsonObject{};
    const bool ddcAllowed = ddc && settings.value("controls/ddc", false).toBool();
    const bool ddcCloud = ddcAllowed && settings.value("modules/windows/ddc_cloud", false).toBool();
    const bool monitorBusy = ddcBusy();
    const bool displayBusy = (displayJob.isRunning() && !displayQuerying) || displayCommandQueued || monitorBusy,
               displayPending = !displayRollback.isEmpty();
    return [=] {
        const auto readings = buildReadings();
        auto allowed = [&](const auto &row) {
            if (row["source"] == "icue") {
                if (!(row["icueAutomation"].toBool() ? automation["enabled"].toBool() : direct))
                    return false;
            } else if (!sources.contains(row["source"].toString()))
                return false;
            return row["source"] != "windows" || windowsBrowserRowAllowed(row, options, displaysEnabled, ddc);
        };
        QVariantList ordinary;
        for (auto value : readings) {
            const auto object = value.toObject();
            if (readingsOnly && !allowed(object))
                continue;
            auto row = object.toVariantMap();
            const auto id = row.value("id").toString();
            if (SensorPresentation::needsMediaSeconds(id, row))
                row["unit"] = QStringLiteral("s");
            if (readingsOnly) {
                ordinary.append(row);
                continue;
            }
            const auto policy = policies[id].toObject();
            const bool diagnostic = AppUsage::automaticDiagnostic(id);
            if (diagnostic) row["automaticDiagnostic"] = true;
            row["enabled"] = diagnostic || selected.contains(id);
            row["shareScope"] = diagnostic ? 3 : selected.contains(id) ? policy["scope"].toInt(1) : 0;
            if (isMediaControlId(id))
                row["mediaControlScope"] = policy["scope"].toInt(1);
            row["highFrequency"] = !diagnostic && policy["high"].toBool();
            row["decimals"] = policy["decimals"].toInt(-1);
            row["favourite"] = favourites.contains(id);
            ordinary.append(row);
        }
        auto browserRows = makeIcueBrowserRows(std::move(ordinary), icue, direct, available, automation,
                                               favourites, readingsOnly);
        if (readingsOnly)
            return BrowserInput{std::move(browserRows), {}};
        for (const auto &value : flux) {
            const auto action = value.toMap();
            const auto id = "flux_" + action["operation"].toString();
            const bool haAllowed = fluxHa && !action["localOnly"].toBool();
            browserRows.append(QVariantMap{
                {"id", id}, {"source", "flux"}, {"group", "f.lux"}, {"name", action["label"]},
                {"controlOnly", true}, {"control", "flux"}, {"operation", action["operation"]},
                {"keywords", action["keywords"]}, {"localOnly", action["localOnly"]},
                {"available", fluxLocal}, {"enabled", haAllowed},
                {"haAllowed", haAllowed}, {"cloudAllowed", haAllowed && fluxCloud},
                {"favourite", favourites.contains(id)}});
        }
        if (custom["enabled"].toBool()) {
            const auto cloudActions = custom["_cloud_actions"].toArray();
            for (auto value : custom["actions"].toArray()) {
                const auto action = value.toObject();
                browserRows.append(QVariantMap{{"id", action["id"].toString()},
                    {"source", "custom"}, {"group", "Saved Commands"},
                    {"name", action["name"].toString()}, {"controlOnly", true},
                    {"control", "custom"}, {"available", action["local_available"].toBool()},
                    {"enabled", action["available"].toBool()},
                    {"haAllowed", action["available"].toBool()},
                    {"cloudAllowed", action["available"].toBool() && custom["cloud"].toBool()
                                         && cloudActions.contains(action["id"])},
                    {"favourite", favourites.contains(action["id"].toString())}});
            }
        }
        if (wallpaper.value("enabled").toBool()) {
            browserRows.append(QVariantMap{
                {"id", "wallpaper_controls"},
                {"source", "wallpaper"},
                {"group", "Playback and wallpapers"},
                {"name", "Player, current wallpaper, playlists, profiles and monitor controls"},
                {"controlOnly", true},
                {"control", "wallpaper"},
                {"available", true},
                {"enabled", wallpaper.value("control_enabled")},
                {"cloudAllowed", wallpaper.value("control_enabled").toBool() && wallpaper.value("cloud").toBool()},
                {"favourite", favourites.contains("wallpaper_controls")},
                {"tooltip",
                 "Open Wallpaper Engine controls. Home Assistant actions use the module control permission."}});
        }
        if (beacn.value("enabled").toBool())
            for (auto v : beacn.value("controls").toList()) {
                auto c = v.toMap();
                const auto controlId = c.value("id").toString();
                const auto id = "beacn_control_" + controlId;
                const bool ready = beacn.value("ready").toBool() && c.value("available").toBool();
                const bool busy = beacn.value("busy").toBool();
                const bool channel = controlId.startsWith("volume_") || controlId.startsWith("mute_") ||
                                     (controlId.startsWith("audience_") && controlId != "audience_device");
                browserRows.append(QVariantMap{
                    {"id", id},
                    {"source", "beacn"},
                    {"group", controlId.startsWith("endpoint_") ? "Windows audio controls" : channel ? "Mixer controls" : "App controls"},
                    {"name", c.value("name")},
                    {"controlOnly", true},
                    {"control", "beacn"},
                    {"beacn", c},
                    {"available", ready && !busy}, {"busy", ready && busy},
                    {"enabled", beacn.value("control_enabled").toBool()},
                    {"cloudAllowed", beacn.value("control_enabled").toBool() && beacn.value("cloud").toBool()},
                    {"favourite", favourites.contains(id)},
                    {"tooltip",
                     "Control BEACN locally. Home Assistant control uses the BEACN module permission."}});
            }
        if (displaysEnabled)
            for (auto v : displayInfo["monitors"].toArray()) {
                auto m = v.toObject();
                const auto monitor = m.value("id").toString();
                const auto panel = monitorValues.value(monitor).toObject();
                QStringList controls;
                if (panel.value("brightness").isDouble())
                    controls.append("Brightness");
                if (panel.value("contrast").isDouble())
                    controls.append("Contrast");
                if (panel.value("input").isDouble() && panel.value("inputs").toArray().size() > 1)
                    controls.append("Input source");
                if (!controls.isEmpty()) {
                    const auto id = "ddc_control_" + monitor;
                    browserRows.prepend(QVariantMap{
                        {"id", id}, {"source", "windows"}, {"group", "Displays / " + m["name"].toString()},
                        {"name", "Monitor settings"}, {"controlOnly", true}, {"control", "ddc"},
                        {"value", controls.join(", ")},
                        {"monitor", monitor}, {"enabled", ddcAllowed}, {"favourite", favourites.contains(id)},
                        {"available", displaysReady && !displayBusy && !displayPending},
                        {"busy", displayBusy}, {"pending", displayPending},
                        {"haAllowed", ddcAllowed}, {"cloudAllowed", ddcCloud},
                        {"tooltip", "DDC/CI monitor brightness, contrast and input source, where supported."}});
                }
                QVariantList options{QVariantMap{{"id", "disconnect"}, {"name", "Disconnected"}},
                                     QVariantMap{{"id", "extend"}, {"name", "Extended"}}};
                QString value = m["enabled"].toBool() ? "extend" : "disconnect";
                for (auto other : displayInfo["monitors"].toArray()) {
                    auto o = other.toObject();
                    if (o["id"] == m["id"] || !o["enabled"].toBool())
                        continue;
                    options.append(QVariantMap{{"id", "mirror:" + o["id"].toString()},
                                               {"name", "Mirror " + o["name"].toString()}});
                    if (m["enabled"].toBool() && m["group"] == o["group"])
                        value = "mirror:" + o["id"].toString();
                }
                browserRows.prepend(QVariantMap{
                    {"id", "display_control_" + m["id"].toString()},
                    {"source", "windows"},
                    {"group", "Displays / " + m["name"].toString()},
                    {"name", "Display controls"},
                    {"favourite", favourites.contains("display_control_" + m["id"].toString())},
                    {"controlOnly", true},
                    {"control", "display"},
                    {"monitor", m["id"].toString()},
                    {"options", options},
                    {"value", value},
                    {"available", displaysReady && !displayBusy && !displayPending},
                    {"busy", displayBusy}, {"pending", displayPending},
                    {"enabled", displayAllowed},
                    {"cloudAllowed", displayAllowed},
                    {"primary", m["primary"].toBool()},
                    {"desktopEnabled", m["enabled"].toBool()}});
            }
        BrowserInput result;
        for (const auto &value : browserRows) {
            const auto row = value.toMap();
            // Category sharing includes offline and filtered readings, but never
            // readings hidden by the user's collection permissions.
            if (!allowed(row))
                continue;
            const auto category =
                row.value("categoryKey", row["source"].toString() + " / " + row["group"].toString())
                    .toString();
            auto &ids = result.categoryReadings[category];
            if (!row["controlOnly"].toBool() && !row["automaticDiagnostic"].toBool())
                ids.append(row["id"].toString());
            result.rows.append(value);
        }
        return result;
    };
}

// Precompute names, aliases and group metadata once per catalogue refresh. A
// query only scans these compact entries and copies references to matching rows.
Controller::BrowserSearchIndex Controller::indexBrowserRows(const QVariantList &rows) {
    BrowserSearchIndex index;
    index.grouped = BrowserModel::prepareCategories(formatBrowser(rows, {{"source", "all"}}, {}));
    index.entries.resize(index.grouped.rows.size());
    for (const auto &group : index.grouped.groups)
        for (int n = group.first + 1; n < group.first + group.count; ++n) {
            const auto row = index.grouped.rows[n].toMap();
            index.entries[n] = {SensorSearch::textFor(row), row.value("source").toString(), row.value("id").toString(),
                                row.value("enabled").toBool(), row.value("favourite").toBool()};
        }
    return index;
}

BrowserModel::Categories Controller::filterBrowserIndex(const BrowserSearchIndex &index,
                                                        const QVariantMap &filters) {
    const auto words =
        filters.value("query").toString().trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    const auto source = filters.value("source", "all").toString();
    const auto sources = source.split(',');
    const bool selected = filters.value("selected").toBool();
    const bool unshared = filters.value("unshared").toBool();
    const bool favourites = filters.value("favourites").toBool();
    if (words.isEmpty() && source == "all" && !selected && !unshared && !favourites)
        return index.grouped;

    QList<QList<int>> matches(index.grouped.groups.size());
    QSet<QString> visibleGroups, writableGroups;
    for (int g = 0; g < index.grouped.groups.size(); ++g) {
        const auto &group = index.grouped.groups[g];
        bool writable = false;
        for (int n = group.first + 1; n < group.first + group.count; ++n) {
            const auto &entry = index.entries[n];
            if ((source != "all" && !sources.contains(entry.source)) || (selected && !entry.selected) ||
                (unshared && entry.selected) || (favourites && !entry.favourite) ||
                !SensorSearch::matches(entry.text, entry.id, words))
                continue;
            matches[g].append(n);
            writable |= !index.grouped.rows[n].toMap().value("control").toString().isEmpty();
        }
        if (!matches[g].isEmpty()) {
            visibleGroups.insert(group.name);
            if (writable)
                writableGroups.insert(group.name);
            for (const auto &parent : group.ancestors) {
                visibleGroups.insert(parent);
                if (writable)
                    writableGroups.insert(parent);
            }
        }
    }
    BrowserModel::Categories result;
    result.rows.reserve(index.grouped.rows.size());
    for (int g = 0; g < index.grouped.groups.size(); ++g) {
        const auto &group = index.grouped.groups[g];
        if (!visibleGroups.contains(group.name))
            continue;
        result.groups.append(
            {group.name, group.ancestors, int(result.rows.size()), 1 + int(matches[g].size())});
        auto header = index.grouped.rows[group.first].toMap();
        header["writable"] = writableGroups.contains(group.name);
        result.rows.append(header);
        for (const int row : matches[g])
            result.rows.append(index.grouped.rows[row]);
    }
    return result;
}

QVariantList Controller::formatBrowser(QVariantList browserRows, QVariantMap filters,
                                       QSet<QString> collapsed) {
    QMap<QString, QVariantList> groups;
    QMap<QString, QPair<int, int>> counts;
    QMap<QString, QVariantMap> sharingCounts, metadata;
    QSet<QString> writableGroups;
    const auto query = filters.value("query").toString().trimmed();
    const auto words = query.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    const auto source = filters.value("source", "all").toString();
    const auto sources = source.split(',');
    const bool selectedOnly = filters.value("selected", false).toBool();
    const bool unsharedOnly = filters.value("unshared", false).toBool();
    const bool favouritesOnly = filters.value("favourites", false).toBool();
    for (const auto &value : browserRows) {
        const auto row = value.toMap();
        auto key =
            row.value("categoryKey", row["source"].toString() + " / " + row["group"].toString()).toString();
        metadata[key] = row;
        if (!row["controlOnly"].toBool() && !row["automaticDiagnostic"].toBool()) {
            counts[key].first += row["enabled"].toBool() ? 1 : 0;
            ++counts[key].second;
            auto &n = sharingCounts[key];
            const int scope = row["shareScope"].toInt();
            for (auto bit : {1, 2, 3})
                if ((scope & bit) == bit)
                    n[QString::number(bit)] = n[QString::number(bit)].toInt() + 1;
            if (row["highFrequency"].toBool())
                n["high"] = n["high"].toInt() + 1;
        } else if (row.value("control") == "flux") {
            // Keep the category totals independent of filtering and sensor sharing.
            auto &n = sharingCounts[key];
            n["actions"] = n.value("actions").toInt() + 1;
        }
        if (source != "all" && !sources.contains(row["source"].toString()))
            continue;
        if (selectedOnly && !row["enabled"].toBool())
            continue;
        if (unsharedOnly && row["enabled"].toBool())
            continue;
        if (favouritesOnly && !row["favourite"].toBool())
            continue;
        if (!words.isEmpty() && !SensorSearch::matches(SensorSearch::textFor(row), row.value("id").toString(), words))
            continue;
        auto entry = row;
        entry["header"] = false;
        entry["category"] = key;
        groups[key].append(entry);
        if (!row.value("control").toString().isEmpty())
            writableGroups.insert(key);
    }
    // Include ancestors and their control capability even while descendants are
    // collapsed. Search results describe only the entries matching the filters.
    const auto visibleKeys = groups.keys();
    for (const auto &key : visibleKeys) {
        const bool writable = writableGroups.contains(key);
        auto parent = metadata[key]["parentCategory"].toString();
        QSet<QString> seen;
        while (!parent.isEmpty() && !seen.contains(parent)) {
            seen.insert(parent);
            if (!groups.contains(parent))
                groups.insert(parent, {});
            if (writable)
                writableGroups.insert(parent);
            parent = metadata[parent]["parentCategory"].toString();
        }
    }
    QVariantList result;
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        const auto meta = metadata[it.key()];
        const auto parent = meta["parentCategory"].toString();
        int depth = 0;
        bool ancestorClosed = false;
        auto ancestor = parent;
        QSet<QString> seen;
        while (!ancestor.isEmpty() && !seen.contains(ancestor)) {
            seen.insert(ancestor);
            ++depth;
            ancestorClosed |= collapsed.contains(ancestor);
            ancestor = metadata[ancestor]["parentCategory"].toString();
        }
        if (ancestorClosed)
            continue;
        const bool closed = collapsed.contains(it.key());
        QString title = meta["categoryName"].toString();
        if (title.isEmpty()) {
            const auto source = meta["source"].toString();
            title = SensorSearch::moduleName(source);
            if (source != "flux")
                title += it.key().mid(source.size());
        }
        result.append(QVariantMap{{"header", true},
                                  {"category", it.key()},
                                  {"parentCategory", parent},
                                  {"name", title},
                                  {"collapsed", closed},
                                  {"selected", counts[it.key()].first},
                                  {"total", counts[it.key()].second},
                                  {"sharingCounts", sharingCounts[it.key()]},
                                  {"controlOnly", counts[it.key()].second == 0},
                                  {"writable", writableGroups.contains(it.key())},
                                  {"depth", depth}});
        if (!closed)
            for (const auto &value : it.value()) {
                auto row = value.toMap();
                row["depth"] = depth;
                result.append(row);
            }
    }
    return result;
}

void Controller::setBrowserFilters(const QString &query, const QString &source, bool selectedOnly,
                                   bool favouritesOnly, bool unsharedOnly) {
    const QVariantMap filters{{"query", query.left(512)},
                              {"source", source.isEmpty() ? QString("all") : source},
                              {"selected", selectedOnly && !unsharedOnly},
                              {"favourites", favouritesOnly},
                              {"unshared", unsharedOnly}};
    auto previous = browserFilters();
    if (filters == previous)
        return;
    currentBrowserFilters = filters;
    browserResultsReady = false;
    // Keep the query in memory. Only filter preferences need a disk write.
    previous["query"] = filters["query"];
    if (filters != previous)
        scheduleSettingsFlush();
    emit sensorsChanged();
    emit changed();
    if (browserVisible && !browserInteracting)
        refreshBrowserAsync();
}

void Controller::setCategoryCollapsed(const QString &category, bool close) {
    if (close == browserFolding.defaultCollapsed)
        browserFolding.exceptions.remove(category);
    else
        browserFolding.exceptions.insert(category);
    if (browserCategoriesPolicy == collectionGeneration &&
        browserModel.setCollapsed(browserFolding.closed(browserCategories)))
        return;
    emit sensorsChanged();
    if (browserVisible && !browserInteracting)
        refreshBrowserAsync();
}

void Controller::collapseCategories(bool close) {
    browserFolding = {close, {}};
    if (browserCategoriesPolicy == collectionGeneration &&
        browserModel.setCollapsed(browserFolding.closed(browserCategories)))
        return;
    emit sensorsChanged();
    if (browserVisible && !browserInteracting)
        refreshBrowserAsync();
}

QStringList Controller::categorySensorIds(const QString &category) const {
    if (browserInputCache && browserInputCache->metadataRevision == catalogMetadataRevision &&
        browserPolicyMatches(*browserInputCache, sourceOptions()))
        return browserInputCache->categoryReadings.value(category);
    // A click can arrive before the first frame or while a policy change is pending.
    return captureBrowserInput()().categoryReadings.value(category);
}

void Controller::setCategoryEnabled(const QString &category, bool enabled) {
    for (const auto &id : categorySensorIds(category)) {
        if (enabled) {
            selected.insert(id);
            restoreSharingScope(id);
        } else
            unshareReading(id);
    }
    persistSelection();
}

void Controller::updateSharingBit(const QString &id, int bit, bool enabled) {
    auto policy = sensorPolicyForEdit(id);
    if (bit == 4) {
        policy["high"] = enabled;
    } else {
        // A displayed row can be one browser refresh behind the last click.
        const int scope = selected.contains(id) ? policy["scope"].toInt(1) : 0;
        const int updated = enabled ? scope | bit : scope & ~bit;
        policy["scope"] = updated;
        if (updated)
            selected.insert(id);
        else
            selected.remove(id);
    }
    settings.setValue("publishing/" + id, policy.toVariantMap());
    publishingPolicies[id] = policy;
}

void Controller::setSensorSharing(const QString &id, int bit, bool enabled) {
    if (AppUsage::automaticDiagnostic(id) || (bit != 1 && bit != 2 && bit != 4))
        return;
    auto reading = catalog.value(id);
    if (reading.isEmpty()) {
        const QSet<QString> requested{id};
        const auto rows = allReadings(&requested);
        if (rows.isEmpty())
            return;
        reading = rows.first().toObject();
    }
    if (reading["id"] != id || (enabled && !readingBrowserEnabled(reading)))
        return;
    updateSharingBit(id, bit, enabled);
    persistSelection(bit != 4);
}

void Controller::setCategoryPublishing(const QString &category, int bit, bool enabled) {
    if (bit != 1 && bit != 2 && bit != 3 && bit != 4)
        return;
    for (const auto &id : categorySensorIds(category))
        updateSharingBit(id, bit, enabled);
    persistSelection(bit != 4);
}

void Controller::setFavourite(const QString &id, bool enabled) {
    networkPrunePending = !missingNetworkReadings.isEmpty();
    if (enabled)
        favourites.insert(id);
    else
        favourites.remove(id);
    settings.setValue("favourites", QStringList(favourites.begin(), favourites.end()));
    emit sensorsChanged();
    if (browserVisible && !browserInteracting)
        refreshBrowserAsync();
}

void Controller::requestNotificationAccess() {
    if (!moduleEnabled("windows"))
        return;
    if (packageFamily().isEmpty()) {
        log("Reading Windows notifications requires the MSIX installation launched from Start. Portable "
            "monitoring and startup notices remain available.");
        return;
    }
    const QString helper = QCoreApplication::applicationDirPath() + "/helpers/WHAT.WindowsHelper.exe";
    if (!QFileInfo::exists(helper)) {
        const QString message =
            "helpers/WHAT.WindowsHelper.exe is missing from the application folder. Build the Windows bridge "
            "with build-windows-bridge.cmd, then rerun CMake to copy it into the Qt build. Notification "
            "access also requires the optional packaged installation launched from the Start menu.";
        log(message);
        if (!testMode)
            QMessageBox::information(nullptr, "Notification helper missing", message);
        return;
    }
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        log(status == QProcess::NormalExit && code == 0
                ? "Notification access request completed. Check Windows / Notifications collection status."
                : QString("Notification helper exited unsuccessfully (%1).").arg(code));
        process->deleteLater();
        sampleWindows();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, helper](QProcess::ProcessError error) {
        log("Notification helper error: " + process->errorString() + " (" + helper + ")");
        if (error == QProcess::FailedToStart)
            process->deleteLater();
    });
    process->start(helper, {"--request-notifications"});
}

void Controller::enableNativeEvents(quintptr window) {
    if (moduleEnabled("windows"))
        audioMonitor.start(reinterpret_cast<HWND>(window));
    nativeWindow = window;
    qApp->installNativeEventFilter(this);
    powerNotification = RegisterPowerSettingNotification(
        reinterpret_cast<HWND>(window), &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
    WTSRegisterSessionNotification(reinterpret_cast<HWND>(window), NOTIFY_FOR_THIS_SESSION);
}

bool Controller::nativeEventFilter(const QByteArray &, void *message, qintptr *) {
    const auto *msg = static_cast<MSG *>(message);
    if (msg->message == WM_DEVICECHANGE &&
        (msg->wParam == DBT_DEVNODES_CHANGED || msg->wParam == DBT_DEVICEARRIVAL))
        beacnModule.devicesChanged();
    // Registration lasts for the lifetime of the window. Windows may send its
    // only initial state while the module is off. Keep it private until enabled.
    if (msg->message == WM_POWERBROADCAST && msg->wParam == PBT_POWERSETTINGCHANGE && msg->lParam) {
        const auto *setting = reinterpret_cast<POWERBROADCAST_SETTING *>(msg->lParam);
        if (setting->PowerSetting == GUID_CONSOLE_DISPLAY_STATE && setting->DataLength == sizeof(DWORD)) {
            DWORD state;
            memcpy(&state, setting->Data, sizeof(state));
            displayState = state != 0;
            if (moduleEnabled("windows")) {
                publishEvent({"app_display_on"});
                emit sensorsChanged();
            }
        }
    }
    // Each top-level window can receive the power broadcast. Only handle it
    // on our registered window. Interactive resume follows automatic resume.
    const bool powerTransition = msg->message == WM_POWERBROADCAST &&
        msg->hwnd == reinterpret_cast<HWND>(nativeWindow) &&
        (msg->wParam == PBT_APMSUSPEND || msg->wParam == PBT_APMRESUMEAUTOMATIC);
    if (powerTransition) {
        // A short sleep need not expire the normal sample deadline. Discard
        // pending results and DDC edits even when resume arrives by itself.
        windowsSuspended = msg->wParam == PBT_APMSUSPEND;
        const bool windowsEnabled = moduleEnabled("windows");
        const bool hwinfoEnabled = moduleEnabled("hwinfo");
        const bool coretempEnabled = moduleEnabled("coretemp"), nvidiaEnabled = moduleEnabled("nvidia");
        if (windowsEnabled || hwinfoEnabled) ++collectionGeneration;
        if (hwinfoEnabled) {
            hwinfoExpiry.stop();
            pollClock.invalidate();
            latest.valid = false;
            latest.status = windowsSuspended ? tr("Waiting for Windows to resume…") : tr("Waiting for HWiNFO to refresh…");
        }
        // Keep the catalogue and sharing choices while waiting for fresh hardware samples.
        const auto resetReader = [this](QJsonObject &data, QElapsedTimer &clock, quint64 &generation) {
            ++generation;
            clock.invalidate();
            data["connected"] = false;
            data["status"] = windowsSuspended ? tr("Waiting for Windows to resume…") : tr("Refreshing readings…");
        };
        if (coretempEnabled) resetReader(coretempData, coretempClock, coretempGeneration);
        if (nvidiaEnabled) resetReader(nvidiaData, nvidiaClock, nvidiaGeneration);
        if (windowsEnabled) {
            windowsRefreshPending = false;
            invalidateWindowsSamples();
        }
        const bool networkEnabled = moduleEnabled("network"), obsEnabled = moduleEnabled("obs");
        if (networkEnabled)
            resetNetworkPolling(windowsSuspended);
        if (obsEnabled)
            resetObsMonitoring(windowsSuspended);
        if (windowsEnabled || hwinfoEnabled || coretempEnabled || nvidiaEnabled || networkEnabled || obsEnabled) {
            // Discard queued snapshots and tray updates from before this transition.
            publishPolicy();
            emit sensorsChanged();
        }
        if (!windowsSuspended) {
            if (hwinfoEnabled && hwinfoTimer.isActive()) sampleHwinfo();
            if (coretempEnabled) pollCoreTemp();
            if (nvidiaEnabled) pollNvidia();
        }
        if (windowsEnabled && !windowsSuspended) {
            refreshWindowsJobs();
            sampleFastWindows(sourceOptions());
            if (!testMode || sampleTimer.isActive())
                windowsJobsTimer.start(0);
        }
        return false;
    }
    if (!moduleEnabled("windows"))
        return false;
    if (msg->message == WM_DEVICECHANGE || msg->message == WM_WTSSESSION_CHANGE)
        ++collectionGeneration;
    if (msg->message == WM_DISPLAYCHANGE)
        refreshDisplays();
    else if (msg->message == WM_DEVICECHANGE) {
        // Unrelated USB activity should not drop live monitor controls. A changed
        // topology invalidates the DDC samples when this read completes.
        displaySchedule.invalidate();
        pollDisplays();
    }
    auto patch = [this](const QString &id, QJsonValue value) {
        if (!catalog.contains(id))
            return;
        auto row = catalog.value(id);
        row["value"] = value;
        row["available"] = true;
        catalog[id] = row;
        reportedReadingIds["windows"].insert(id);
        historicalReadingIds.remove(id);
        eventVersions[id] = ++eventCounter;
    };
    if (msg->message == AudioMonitor::VolumeMessage) {
        QJsonArray changedIds;
        const auto updateAudio = [&](const QString &id, QJsonValue value) {
            const auto old = catalog.value(id);
            if (old.isEmpty())
                return;
            if (!old.value("available").toBool() || old.value("value") != value)
                changedIds.append(id);
            // Even a repeated reading must supersede an older in-flight sample.
            patch(id, value);
        };
        updateAudio("win_audio_volume", double(msg->wParam) / 10);
        updateAudio("win_audio_muted", bool(msg->lParam));
        if (!changedIds.isEmpty()) {
            publishEvent(changedIds);
            emit sensorsChanged();
        }
    }
    if (msg->message == AudioMonitor::DeviceMessage) {
        audioMonitor.refresh();
        sampleWindows();
    }
    if (msg->message == WM_WTSSESSION_CHANGE && settings.value("sources/session", true).toBool()) {
        if (msg->wParam == WTS_SESSION_LOCK || msg->wParam == WTS_SESSION_UNLOCK) {
            patch("win_locked", msg->wParam == WTS_SESSION_LOCK);
            publishEvent({"win_locked"});
            emit sensorsChanged();
        }
    }
    if (msg->message == WM_DEVICECHANGE || msg->message == WM_WTSSESSION_CHANGE) {
        refreshWindowsJobs();
        sampleWindows();
    }
    return false;
}
