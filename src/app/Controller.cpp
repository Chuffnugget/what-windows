#include "app/Architecture.h"
#include "app/AppRuntime.h"
#include "app/UiMotion.h"
#include "app/StartupRegistration.h"
#include "app/SettingsStore.h"
#include "SoftwareVersions.h"
#include "app/Controller.h"
#include "app/DiagnosticReport.h"
#include "app/ConfigurationFile.h"
#include "app/ExportDestination.h"
#include "comms/SensorDelivery.h"
#include <QSysInfo>
#include <QDesktopServices>
#include "app/PackageIdentity.h"
#include <windows.h>
#include <appmodel.h>
#include <vector>
#include <utility>
#include <wtsapi32.h>
#include <dbt.h>
#include <QtConcurrent>
#include <QProcess>
#include <QJsonArray>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QHostInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTcpServer>
#include <QUuid>
#include <QSslConfiguration>
#include <QSslSocket>
#include <openssl/crypto.h>
#include <QDebug>

namespace {
void writeBrowserPreferences(QSettings &target, const QVariantMap &filters) {
    for (const auto *key : {"source", "selected", "favourites", "unshared"})
        target.setValue(QStringLiteral("browser/") + key, filters.value(key));
}

QString secureServerName() {
    // Called before QWebSocketServer constructs any TLS objects. Do not reselect
    // an already-active backend (Qt warns even when it is the same backend).
    if (QSslSocket::activeBackend() != "openssl" && !QSslSocket::setActiveBackend("openssl"))
        throw std::runtime_error(
            "Could not select the OpenSSL TLS backend. Keep the bundled TLS plugins and DLLs together.");
    return "WHAT";
}
} // namespace

Controller::Controller(const QString &dir, bool testing, QObject *parent, ProfileMode profile)
    : QObject(parent), directory(dir), testMode(testing), isolatedProfile(profile == ProfileMode::Isolated),
      settings(SettingsStore::profilePath(dir, testing), SettingsStore::format()),
      server((secureServerName(), this)), discovery(this) {
    settingsFlushTimer.setSingleShot(true);
    settingsFlushTimer.setInterval(200);
    connect(&settingsFlushTimer, &QTimer::timeout, this, &Controller::flushSettingsAsync);
    settingsFlushJob.onStatus = [this](const QString &error) {
        if (!error.isEmpty())
            log("Settings persistence failed: " + error);
        if (settingsFlushPending)
            settingsFlushTimer.start();
    };
    uiRefreshTimer.setSingleShot(true);
    uiRefreshTimer.setInterval(100);
    connect(this, &Controller::changed, this, [this] {
        if (!mainUiPresented)
            uiInfoValid = false;
        else if (!uiRefreshTimer.isActive())
            uiRefreshTimer.start();
    });
    connect(&uiRefreshTimer, &QTimer::timeout, this, [this] {
        uiInfoValid = false;
        emit uiChanged();
    });
    diagnosticsRefreshTimer.setInterval(1000);
    connect(&diagnosticsRefreshTimer, &QTimer::timeout, this, [this] {
        diagnosticsDirty = true;
        emit diagnosticsChanged();
    });
    snapshotTimer.setSingleShot(true);
    snapshotTimer.setInterval(50);
    connect(&snapshotTimer, &QTimer::timeout, this, &Controller::dispatchSnapshot);
    snapshotJob.onStatus = [this](const QString &error) {
        if (!error.isEmpty()) {
            log("Snapshot preparation failed: " + error);
            if (server.isListening()) {
                snapshotPending = true;
                snapshotTimer.start();
            }
        }
    };
    optionalWindows = new OptionalWindowsSources(this);
    connect(optionalWindows, &OptionalWindowsSources::readingsReady, this,
            [this](const QString &feature, const QJsonArray &rows) {
                mergeReadings("windows", rows, OptionalWindows::scopeForId("win_opt_" + feature + "_status"));
                publish();
                emit sensorsChanged();
            });
    connect(optionalWindows, &OptionalWindowsSources::issuesChanged, this, &Controller::changed);
    // Normalise the legacy QML string values before restoring any portable settings.
    if (!settings.value("browser/boolean_encoding_v2", false).toBool()) {
        for (const auto *key : {"browser/selected", "browser/favourites"}) {
            if (settings.contains(key))
                settings.setValue(key, settings.value(key).toBool());
        }
        settings.setValue("browser/boolean_encoding_v2", true);
        settings.sync();
    }
    startupConfigurationMessage = ConfigurationFile::applyPending(settings);
    // Preserve the old combined Windows Update opt-in exactly once.
    if (!settings.value("migrations/update_restart").toBool()) {
        if (!settings.contains("sources/update_restart") && settings.value("sources/windows_updates").toBool())
            settings.setValue("sources/update_restart", true);
        settings.setValue("migrations/update_restart", true);
    }
    initialiseWizard();
    if (!DeliveryRates::validPreset(settings.value("publishingPreset").toString())) {
        const bool custom = settings.contains("publishingNormalMs") || settings.contains("publishingHighMs");
        settings.setValue("publishingPreset", custom ? QStringLiteral("custom") : QStringLiteral("realtime"));
    }
    connect(&server, &NetworkService::publishingStatsReady, this, &Controller::publishingStatsReady);
    if (!testMode && !isolatedProfile) {
        QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      QSettings::NativeFormat);
        // Early versions did not save the default. Preserve tray startup for
        // existing autostart users; fresh installations still open their window.
        if (!settings.contains("start_minimised") &&
            StartupRegistration::isWhatCommand(run.value("WHAT").toString(), packageFamily()))
            settings.setValue("start_minimised", true);
        refreshStartup();
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive && !startupBusy)
                refreshStartup();
        });
    }
    // Pairing-address visibility belongs to the current UI session.
    settings.remove("hide_connection");
    settings.remove("ui/timing/tooltips");
    homeAssistantWeb = new HomeAssistantWeb(settings, directory, testMode, this);
    connect(homeAssistantWeb, &HomeAssistantWeb::configurationChanged, this, &Controller::scheduleSettingsFlush);
    connect(homeAssistantWeb, &HomeAssistantWeb::configurationChanged, this, &Controller::changed);
    connect(homeAssistantWeb, &HomeAssistantWeb::browserChanged, this, &Controller::changed);
    connect(homeAssistantWeb, &HomeAssistantWeb::diagnostic, this, &Controller::log);
    desktop = new WhatDesktop(settings, directory, testMode, this);
    connect(desktop, &WhatDesktop::monitorCommand, this, [this](const QVariantMap &args) {
        if (desktop && desktop->enabled() && args.value("operation") == "ddc")
            localDisplayCommand(args);
    });
    connect(desktop, &WhatDesktop::monitorStateRequested, this, [this] {
        desktop->setDisplays(displays());
    });
    connect(desktop, &WhatDesktop::configurationChanged, this, &Controller::scheduleSettingsFlush);
    connect(desktop, &WhatDesktop::configurationChanged, this, &Controller::changed);
    connect(desktop, &WhatDesktop::stateChanged, this, &Controller::changed);
    connect(desktop, &WhatDesktop::diagnostic, this, &Controller::log);
    savedColours = new ColourPalette(settings, this);
    connect(savedColours, &ColourPalette::changed, this, &Controller::scheduleSettingsFlush);
    appClock.start();
    startAppMonitoring();
    refreshPublishingPolicies();
    browserJob.onStatus = [this](const QString &error) {
        if (!error.isEmpty()) {
            browserPending = false;
            log("Sensor browser preparation failed: " + error);
            emit browserLoadingChanged();
        }
    };
    browserSearchJob.onStatus = browserJob.onStatus;
    browserRefreshTimer.setInterval(200);
    connect(&browserRefreshTimer, &QTimer::timeout, this, [this] {
        if (browserPending && browserVisible && !browserInteracting) {
            refreshBrowserAsync();
        }
    });
    browserRefreshTimer.start();
    metadataTimer.setSingleShot(true);
    metadataTimer.setInterval(500);
    connect(&metadataTimer, &QTimer::timeout, this, &Controller::persistCatalog);
    sensorTray = new SensorTrayManager(settings.fileName(), testing, this);
    sensorTray->setDesktopEnabled(desktop->enabled());
    connect(desktop, &WhatDesktop::configurationChanged, sensorTray, [this] {
        sensorTray->setDesktopEnabled(desktop->enabled());
    });
    connect(sensorTray, &SensorTrayManager::desktopActionRequested, desktop, &WhatDesktop::performIconAction);
    connect(sensorTray, &SensorTrayManager::configurationChanged, this, &Controller::scheduleSettingsFlush);
    connect(sensorTray->taskbarIcons(), &TaskbarIconManager::configurationChanged, this,
            &Controller::scheduleSettingsFlush);
    const auto sensorBindingsChanged = [this] { networkPrunePending = !missingNetworkReadings.isEmpty(); };
    connect(sensorTray, &SensorTrayManager::configurationChanged, this, sensorBindingsChanged);
    connect(sensorTray->taskbarIcons(), &TaskbarIconManager::configurationChanged, this, sensorBindingsChanged);
    connect(desktop->homeAssistant(), &DesktopHomeAssistant::localOriginsChanged, this, sensorBindingsChanged);
    connect(desktop->homeAssistant(), &DesktopHomeAssistant::installationsChanged, this, sensorBindingsChanged);
    connect(desktop->homeAssistant(), &DesktopHomeAssistant::watchCapacityAvailable, this, sensorBindingsChanged);
    connect(&sensorTrayTimer, &QTimer::timeout, this, [this] {
        if (trayMetadataRevision != catalogMetadataRevision || trayCollectionGeneration != collectionGeneration ||
            trayPolicyRevision != snapshotEpoch) {
            sensorTray->invalidatePickerCatalogue();
            trayMetadataRevision = catalogMetadataRevision;
            trayCollectionGeneration = collectionGeneration;
            trayPolicyRevision = snapshotEpoch;
        }
        QSet<QString> trayIds = sensorTray->pickerPreviewIds();
        for (auto item : sensorTray->entries()) {
            const auto row = item.toMap();
            if (row["target"] == "desktop" && !desktop->enabled()) continue;
            const auto sensor = row.value("sensor", row["id"]).toString();
            if (!sensor.isEmpty())
                trayIds.insert(sensor);
        }
        for (auto item : sensorTray->taskbarIcons()->entries()) {
            if (item.toMap()["target"] == "desktop" && !desktop->enabled()) continue;
            const auto sensor = item.toMap()["sensor"].toString();
            if (!sensor.isEmpty())
                trayIds.insert(sensor);
        }
        const auto desktopIds = desktop->homeAssistant()->localReadingIds();
        const bool picking = sensorTray->isPickerActive();
        const bool catalogue = sensorTray->needsPickerCatalogue();
        if (trayIds.isEmpty() && !catalogue && desktopIds.isEmpty())
            return;
        if (trayJob.isRunning())
            return;
        const auto build = catalogue ? captureBrowserInput(true) : std::function<BrowserInput()>{};
        const bool needsTray = catalogue || !trayIds.isEmpty();
        trayIds.unite(desktopIds);
        const auto selectedBuild = captureReadings(&trayIds);
        const auto entries = sensorTray->entries();
        const auto icons = sensorTray->taskbarIcons()->entries();
        trayJob.submit(
            [build, selectedBuild, catalogue, desktopIds] {
                QVariantList rows;
                if (!catalogue || !desktopIds.isEmpty()) {
                    for (const auto &value : selectedBuild())
                        rows.append(value.toObject().toVariantMap());
                }
                return qMakePair(SensorTrayManager::indexReadings(catalogue ? build().rows : rows), rows);
            },
            [this, entries, icons, catalogue, picking, needsTray, desktopIds, metadata = trayMetadataRevision,
             collection = trayCollectionGeneration, policy = trayPolicyRevision](const auto &rows) {
                if (collection != collectionGeneration || policy != snapshotEpoch)
                    return;
                if (needsTray && entries == sensorTray->entries() && icons == sensorTray->taskbarIcons()->entries() &&
                    picking == sensorTray->isPickerActive() && metadata == catalogMetadataRevision)
                    sensorTray->setReadingIndex(rows.first, catalogue);
                if (!desktopIds.isEmpty())
                    desktop->homeAssistant()->updateLocalReadings(desktopIds, rows.second);
            });
    });
    sensorTrayTimer.start(250);
    connect(&wallpaperTimer, &QTimer::timeout, this, &Controller::refreshWallpaper);
    wallpaperTimer.start(15000);
    initBeacn();
    connect(&voicemeeterTimer, &QTimer::timeout, this, &Controller::pollVoicemeeter);
    voicemeeterMeterTimer.setInterval(80);
    connect(&voicemeeterMeterTimer, &QTimer::timeout, this, &Controller::sampleVoicemeeterMeters);
    configureVoicemeeter();
    QTimer::singleShot(0, this, &Controller::refreshWallpaper);
    if (!testMode)
        QTimer::singleShot(0, this, &Controller::ensureSpecs);
    auto refreshAddresses = [this] {
        if (addressJob.isRunning())
            return;
        addressJob.submit(
            [] {
                QStringList addresses;
                for (const auto &iface : QNetworkInterface::allInterfaces()) {
                    if (!(iface.flags() & QNetworkInterface::IsUp) ||
                        iface.flags() & QNetworkInterface::IsLoopBack)
                        continue;
                    for (const auto &entry : iface.addressEntries())
                        if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                            addresses << entry.ip().toString();
                }
                addresses.removeDuplicates();
                return addresses;
            },
            [this](QStringList addresses) {
                if (cachedAddresses != addresses) {
                    cachedAddresses = addresses;
                    server.setDirectHost(cachedAddresses.value(0));
                    emit changed();
                }
            });
    };
    connect(&addressTimer, &QTimer::timeout, this, refreshAddresses);
    addressTimer.start(15000);
    refreshAddresses();
    setupDisplays();
    // Only polls while a shell command is streaming output; see handleCommand.
    commandStreamTimer.setInterval(100);
    connect(&commandStreamTimer, &QTimer::timeout, this, &Controller::flushCommandStream);
    if (!startupConfigurationMessage.isEmpty())
        log(startupConfigurationMessage);
    log("Configuration (QSettings YAML): " + settings.fileName());
    log("Configuration contents: app and module settings, sensor selections, custom sensors, "
        "saved commands and icon settings");
    log("Configuration import (created when scheduled): " + settings.fileName() + ".import.yaml");
    const auto mqttFiles = settings.value("mqtt/options").toMap();
    for (const auto &entry : {std::pair{"ca", "MQTT CA certificate"},
                              std::pair{"certificate", "MQTT client certificate"},
                              std::pair{"key", "MQTT private key"}}) {
        const auto path = mqttFiles.value(entry.first).toString();
        if (!path.isEmpty())
            log(QString::fromLatin1(entry.second) + ": " + QFileInfo(path).absoluteFilePath());
    }
    log("Executable: " + QCoreApplication::applicationFilePath());
    log("Profile: " + directory);
    log("Architecture: " + Architecture::name());
    for (const auto &reason : Architecture::unavailableModules())
        log(reason.toString());
    log("Worker threads: storage, Windows sensors, slow sources, HWiNFO, commands and WebSocket "
        "communications");
    connect(&server, &NetworkService::commandRequested, this, &Controller::handleCommand);
    initCustomSources();
    initAnnouncements();
    connect(&coretempTimer, &QTimer::timeout, this, &Controller::pollCoreTemp);
    coretempTimer.start(qBound(500, settings.value("modules/coretemp/poll_ms", 2000).toInt(), 60000));
    coretempJob.onStatus = [this](QString error) {
        if (coretempJobGeneration != coretempGeneration) {
            pollCoreTemp();
            return;
        }
        workerStatus("Core Temp reader", error);
        if (!error.isEmpty())
            acceptCoreTemp({{"connected", false}, {"status", error}});
    };
    connect(&nvidiaTimer, &QTimer::timeout, this, &Controller::pollNvidia);
    nvidiaTimer.start(qBound(500, settings.value("modules/nvidia/poll_ms", 2000).toInt(), 60000));
    nvidiaJob.onStatus = [this](QString error) {
        if (nvidiaJobGeneration != nvidiaGeneration) {
            pollNvidia();
            return;
        }
        workerStatus("NVIDIA NVML", error);
        if (!error.isEmpty())
            acceptNvidia({{"connected", false}, {"status", tr("NVIDIA readings could not be collected.")}});
    };
    pollNvidia();
    connect(&icueTimer, &QTimer::timeout, this, &Controller::pollIcue);
    icueTimer.start(2000);
    inventoryJob.onStatus = [this](QString error) {
        workerStatus("Storage inventory", error);
        if (!error.isEmpty()) {
            inventoryClock.invalidate();
            publish();
            emit sensorsChanged();
        }
    };
    windowsJob.onStatus = [this](QString error) {
        // The worker clears busy before this callback, including on exceptions.
        // Replace a superseded scan once with the latest options.
        if (windowsRefreshPending) {
            sampleFastWindows(sourceOptions());
            return;
        }
        if (windowsJobGeneration != collectionGeneration)
            return;
        workerStatus("Windows sensors", error);
        if (!error.isEmpty()) {
            windowsClock.invalidate();
            publish();
            emit sensorsChanged();
        }
    };
    slowJob.onStatus = [this](QString error) {
        workerStatus("Slow Windows sources", error);
        if (!error.isEmpty()) {
            windowsSlowClock.invalidate();
            publish();
            emit sensorsChanged();
        }
    };
    hwinfoJob.onStatus = [this](QString error) {
        if (hwinfoJobGeneration != collectionGeneration) {
            if (hwinfoTimer.isActive()) sampleHwinfo();
            return;
        }
        workerStatus("HWiNFO reader", error);
        if (!error.isEmpty()) {
            latest.valid = false;
            latest.status = error;
            updateHwinfoStatus(true);
        }
    };
    certificateJob.onStatus = [this](QString error) {
        workerStatus("TLS certificate renewal", error);
        if (!error.isEmpty()) {
            settingsStatus = "Secure identity unavailable: " + error;
            if (!tlsReady)
                serverStatus = settingsStatus;
            emit changed();
        }
    };
    connect(this, &Controller::sensorsChanged, this, [this] {
        browserPending = true;
        ++browserGeneration;
        if (!browserResultsReady)
            emit browserLoadingChanged();
    });
    for (const auto &id : settings.value("favourites").toStringList())
        favourites.insert(id);
    // Folding belongs to this session. Every newly discovered group starts closed.
    settings.remove("collapsed");
    settings.remove("icue/led_groups");
    // Searches don't persist between runs (early betas saved them).
    settings.remove("browser/query");
    restoreCatalog();
    deviceId = settings.value("device_id").toString();
    if (deviceId.isEmpty()) {
        deviceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings.setValue("device_id", deviceId);
    }
    if (testMode && settings.contains("test_token"))
        token = settings.value("test_token").toString();
    else if (!testMode && settings.contains("token")) {
        if (!settings.contains("connections/installations")) {
            try {
                token = QString::fromLatin1(
                    unprotectSecret(QByteArray::fromBase64(settings.value("token").toByteArray())));
            } catch (const std::exception &) {
                // Preserve the encrypted credential for recovery. The installation
                // stays disconnected until its token is explicitly replaced.
                log("Pairing token could not be read. Use Replace Token in Pair This PC, then "
                    "reconfigure the existing Home Assistant entry.");
            }
        }
    } else
        generateToken();
    initialiseInstallations();
    auto *desktopBridge = desktop->homeAssistant();
    desktopBridge->setLocalSource(deviceId, &settings);
    desktopBridge->setInstallations(installations(), defaultInstallationId());
    connect(this, &Controller::installationConfigurationChanged, desktopBridge, [this, desktopBridge] {
        desktopBridge->setInstallations(installations(), defaultInstallationId());
    });
    connect(&server, &NetworkService::installationState, desktopBridge, &DesktopHomeAssistant::setConnection);
    connect(&server, &NetworkService::desktopRoute, desktopBridge, &DesktopHomeAssistant::setRoute);
    connect(&server, &NetworkService::desktopMessage, desktopBridge, &DesktopHomeAssistant::receiveMessage);
    connect(desktopBridge, &DesktopHomeAssistant::request, &server, &NetworkService::sendDesktopRequest);
    for (const auto &s : settings.value("selected").toStringList())
        if (!AppUsage::automaticDiagnostic(s))
            selected.insert(s);
    initMonitors();
    if (!QSslSocket::supportsSsl())
        throw std::runtime_error(
            "TLS unavailable. Keep the bundled OpenSSL DLLs and tls plugins beside WHAT.exe.");
    auto acceptIdentity = [this](const TlsIdentity &identity) {
        fingerprint = identity.fingerprint;
        emit lanEndpointChanged();
        auto ssl = QSslConfiguration::defaultConfiguration();
        ssl.setLocalCertificate(identity.certificate);
        ssl.setPrivateKey(identity.key);
        ssl.setProtocol(QSsl::TlsV1_2OrLater);
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone); // Clients authenticate using the application token.
        tlsConfiguration = ssl;
        if (QDateTime::currentDateTimeUtc().daysTo(identity.certificate.expiryDate()) < 90)
            log("Home Assistant TLS certificate expires soon or has expired. Renew in Settings and update the "
                "fingerprint in Home Assistant.");
        server.configure(deviceId, token, ssl);
        tlsReady = true;
    };
    if (testMode)
        acceptIdentity(TlsIdentity::loadOrCreate(directory, true));
    else
        certificateJob.submit([path = directory] { return TlsIdentity::loadOrCreate(path, false); },
                              [this, acceptIdentity](TlsIdentity identity) {
                                  acceptIdentity(identity);
                                  if (settings.value("service_enabled", true).toBool())
                                      startService();
                                  emit changed();
                              });
    connect(&server, &NetworkService::listenFinished, this,
            [this](quint64, bool ok, quint16 port, QString error) {
                emit lanEndpointChanged();
                if (!settings.value("service_enabled", true).toBool())
                    return;
                const auto desired = qBound(1024, settings.value("port", 48765).toInt(), 65535);
                if (port != desired) {
                    server.close();
                    server.listenAsync(QHostAddress::Any, quint16(desired));
                    return;
                }
                if (!ok) {
                    serverStatus = QString("Could not start on port %1: %2").arg(port).arg(error);
                    log(serverStatus);
                    if (activePort && port != activePort) {
                        settings.setValue("port", activePort);
                        scheduleSettingsFlush();
                        settingsStatus = tr("Could not use port %1. The saved port is still %2.").arg(port).arg(activePort);
                        emit apiPortChangeFailed(port, settingsStatus);
                        server.listenAsync(QHostAddress::Any, quint16(activePort));
                    }
                    emit changed();
                    return;
                }
                if (port != activePort)
                    settingsStatus = tr("Port %1 applied. Reconfigure this PC's port in Home Assistant.").arg(port);
                activePort = port;
                serverStatus = QString("WebSocket server listening · TLS on port %1").arg(port);
                discovery.start(deviceId, port);
                publishTimer.start();
                publishPolicy();
                log(serverStatus);
                emit changed();
            });
    connect(&server, &NetworkService::reconnectionsChanged, this, [this](quint64 total) {
        repeatConnections = total;
    });
    connect(&server, &NetworkService::commandSessionEnded, this, [this](const QString &session) {
        if (session == entityCleanupSession)
            expireDisconnectedCleanup();
    });
    connect(&server, &NetworkService::clientCount, this, [this](int count) {
        expireDisconnectedCleanup();
        if (clientCount > 0 && count == 0)
            connectionWaitingSince = QDateTime::currentMSecsSinceEpoch();
        clientCount = count;
        log(QString("Home Assistant clients: %1").arg(count));
        emit changed();
    });
    connect(&server, &NetworkService::transmitted, this,
            [this] { lastTransmission = QDateTime::currentDateTimeUtc(); });
    connect(&server, &NetworkService::haCommunication, this, [this](qint64 timestamp) {
        haCommunicationTime = timestamp;
        emit haCommunicationChanged();
    });
    connect(&server, &NetworkService::feedbackSupport, this, [this](bool supported) {
        haFeedbackAvailable = supported;
        emit haCommunicationChanged();
        if (!supported && !haEntityLookup.isEmpty()) {
            haEntityLookup["entities"] = QStringList{};
            haEntityLookup.remove("entries");
            haEntityLookup.remove("sources");
            haEntityLookup["message"] = "Connect Home Assistant with the updated WHAT integration to look up entity IDs.";
            emit haEntityChanged();
        }
    });
    connect(&server, &NetworkService::entityLookupResult, this,
            [this](const QString &reading, const QStringList &entities, const QString &message) {
        if (reading.isEmpty() || haEntityLookup["reading"].toString() != reading)
            return;
        const QVariantMap result{{"reading", reading}, {"entities", entities}, {"message", message}};
        if (haEntityLookup != result) {
            haEntityLookup = result;
            emit haEntityChanged();
        }
    });
    connect(&server, &NetworkService::installationEntityLookup, this,
            [this](const QString &installation, const QString &reading,
                   const QStringList &entities, const QString &message) {
        if (reading.isEmpty() || haEntityLookup["reading"].toString() != reading)
            return;
        auto sources = haEntityLookup.value("sources").toMap();
        sources[installation] = QVariantMap{{"entities", entities}, {"message", message}};
        refreshHaEntityLookup(sources);
    });
    connect(&server, &NetworkService::diagnostic, this, &Controller::log);
    server.setDiagnostics(settings.value("diagnostics/logging", false).toBool());
    connect(&server, &NetworkService::transportState, this, [this](QString transport, QString tls) {
        connectionTransport = transport;
        connectionTls = tls;
        emit changed();
    });
    connect(&discovery, &Discovery::status, this, [this](const QString &s) {
        discoveryStatus = s;
        log(s);
        emit changed();
    });
    connect(&sampleTimer, &QTimer::timeout, this,
            testMode ? &Controller::sample : &Controller::sampleWindows);
    windowsJobsTimer.setTimerType(Qt::PreciseTimer);
    windowsJobsTimer.setSingleShot(true);
    connect(&windowsJobsTimer, &QTimer::timeout, this, &Controller::sampleWindowsJobs);
    connect(&publishTimer, &QTimer::timeout, this, &Controller::publish);
    // Independent test profiles bind their own loopback port. A configured
    // port keeps its normal meaning, including on service restart.
    const int savedPort = settings.value("port", testMode ? 0 : 48765).toInt();
    activePort = testMode && savedPort == 0 ? 0 : qBound(1024, savedPort, 65535);
    sampleTimer.setInterval(int(qBound(0.5, settings.value("sample_seconds", 1).toDouble(), 60.0) * 1000));
    publishTimer.setInterval(qBound(1, settings.value("publish_seconds", 5).toInt(), 300) * 1000);
    // Include saved f.lux selections in the first snapshot, before the first POST.
    fluxExpiry.setSingleShot(true);
    fluxExpiry.setTimerType(Qt::PreciseTimer);
    connect(&fluxExpiry, &QTimer::timeout, this, &Controller::expireFlux);
    connect(&fluxReceiver, &FluxReceiver::sampleReceived, this, &Controller::acceptFlux);
    fluxProbeTimer.setInterval(60000);
    fluxProbeTimer.setTimerType(Qt::VeryCoarseTimer);
    connect(&fluxProbeTimer, &QTimer::timeout, this, &Controller::refreshFluxControls);
    if (moduleEnabled("flux"))
        configureFlux();
    if (fluxExtended())
        configureFluxExtended();
    if (settings.value("service_enabled", true).toBool())
        startService();
    else {
        serverStatus = "WebSocket server stopped";
        discoveryStatus = "Discovery stopped";
    }
    sampleTimer.start();
    hwinfoExpiry.setSingleShot(true);
    hwinfoExpiry.setTimerType(Qt::PreciseTimer);
    connect(&hwinfoExpiry, &QTimer::timeout, this, [this] { updateHwinfoStatus(); });
    sample();
    connect(&hwinfoTimer, &QTimer::timeout, this, &Controller::sampleHwinfo);
    hwinfoIntervalMs = qBound(100, settings.value("hwinfo_check_ms", 100).toInt(), 10000);
    updateHwinfoTimer();
    log(QString("Streaming: native lock/display/audio events; HWiNFO check interval %1 ms; changes batched "
                "within 50 ms; slow sources scheduled separately")
            .arg(hwinfoTimer.interval()));
    log(QString("WHAT %1 started; HWiNFO source %2; collection interval %3 ms")
            .arg(QCoreApplication::applicationVersion(),
                 settings.value("sources/hwinfo", true).toBool() ? "enabled" : "disabled")
            .arg(sampleTimer.interval()));
    auto *healthLog = new QTimer(this);
    connect(healthLog, &QTimer::timeout, this, [this] {
        // Recheck certificate dates even if no modules or connections are active.
        emit changed();
        log(QString("Health: %1; last read: %2; sample age %3 s; %4 live HWiNFO readings; Windows %5; %6 "
                    "authenticated Home Assistant clients")
                .arg(sourceStatus(), latest.status)
                .arg(age())
                .arg(latest.readings.size())
                .arg(windowsClock.isValid() &&
                             windowsClock.elapsed() < qMax(30000, sampleTimer.interval() * 3)
                         ? "current"
                         : "waiting/stale")
                .arg(clientCount));
    });
    healthLog->start(60000);
    lighting = new DynamicLighting(this);
    connect(lighting, &DynamicLighting::changed, this, [this] {
        const auto status = lighting->state()["status"].toString();
        const bool failed = status.contains("failed", Qt::CaseInsensitive) ||
                            status.contains("timed out", Qt::CaseInsensitive) ||
                            status.contains("stopped", Qt::CaseInsensitive);
        workerStatus("Dynamic Lighting", failed ? status : QString{});
        emit dynamicLightingChanged();
        publish();
    });
    lighting->setEnabled(
        moduleEnabled("windows") && settings.value("modules/windows/lighting", false).toBool(), testMode);
    settings.sync();
}

Controller::~Controller() {
    ++*ddcGeneration;
    // Revoke queued remote work before settings or provider shutdown can stall.
    ++*localIcueEpoch;
    ++*commandEpoch;
    ++*fluxEpoch;
    fluxProbeTimer.stop();
    fluxReceiver.stop();
    nvidiaJob.post([session = std::move(nvidiaSession)] { session->reset(); });
    delete optionalWindows;
    optionalWindows = nullptr;
    delete desktop;
    desktop = nullptr;
    // The browser's final PiP position still needs the live settings object.
    homeAssistantWeb->disconnect(this);
    delete homeAssistantWeb;
    homeAssistantWeb = nullptr;
    // The worker may outlive this controller. Finish any in-progress assignments
    // and cancel queued ones before committing the latest preferences on close.
    {
        QMutexLocker lock(&filterWrites->mutex);
        filterWrites->closed = true;
    }
    if (currentBrowserFilters)
        writeBrowserPreferences(settings, *currentBrowserFilters);
    settings.sync();
    if (lighting) {
        lighting->disconnect(this);
        delete lighting;
        lighting = nullptr;
    }
    if (voicemeeterRemote)
        voicemeeterJob->post([remote = std::move(voicemeeterRemote)] { remote->disconnect(); });
    qApp->removeNativeEventFilter(this);
    if (powerNotification)
        UnregisterPowerSettingNotification(powerNotification);
    if (nativeWindow)
        WTSUnRegisterSessionNotification(reinterpret_cast<HWND>(nativeWindow));
    discovery.stop();
    server.close();
}

void Controller::scheduleSettingsFlush() {
    // Do not restart an active timer: continuous edits must still reach disk periodically.
    settingsFlushPending = true;
    if (!settingsFlushTimer.isActive())
        settingsFlushTimer.start();
}

void Controller::flushSettingsAsync() {
    if (!settingsFlushPending || settingsFlushJob.isRunning())
        return;
    settingsFlushPending = false;
    const auto path = settings.fileName();
    const auto filters = currentBrowserFilters;
    settingsFlushJob.submit(
        [path, filters, writes = filterWrites] {
            // QSettings instances share in-process changes; use a worker-owned instance.
            QSettings output(path, SettingsStore::format());
            if (filters) {
                QMutexLocker lock(&writes->mutex);
                if (writes->closed)
                    return true;
                writeBrowserPreferences(output, *filters);
            }
            output.sync();
            return output.status() == QSettings::NoError;
        },
        [this](bool ok) {
            if (!ok)
                log("Could not persist settings");
            if (settingsFlushPending)
                settingsFlushTimer.start();
        });
}

void Controller::setStartupEnabled(bool enabled) {
    if (!testMode)
        refreshStartup(enabled);
}

void Controller::refreshStartup(std::optional<bool> enabled) {
    if (isolatedProfile) return; // Never register a bare executable for a --data-dir profile.
    if (startupBusy) {
        if (enabled)
            pendingStartup = enabled;
        return;
    }
    startupBusy = true;
    QtConcurrent::run([executable = QCoreApplication::applicationFilePath(), family = packageFamily(), enabled] {
        QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      QSettings::NativeFormat);
        return StartupRegistration::update(run, executable, family, enabled);
    }).then(this, [this](StartupRegistration::State state) {
        startupBusy = false;
        startupActive = state.enabled;
        if (pendingStartup) {
            const auto requested = *pendingStartup;
            pendingStartup.reset();
            if (requested != startupActive) {
                refreshStartup(requested);
                return;
            }
        }
        if (!state.error.isEmpty()) {
            settingsStatus = state.error;
            log(state.error);
        }
        emit changed();
    });
}

void Controller::generateToken() {
    QByteArray bytes(32, Qt::Uninitialized);
    for (int i = 0; i < bytes.size(); i += 4) {
        const quint32 random = QRandomGenerator::system()->generate();
        memcpy(bytes.data() + i, &random, 4);
    }
    token = QString::fromLatin1(bytes.toHex());
    if (testMode)
        settings.setValue("test_token", token);
    else
        settings.setValue("token", protectSecret(token.toLatin1()).toBase64());
    settings.sync();
}

qint64 Controller::age() const {
    return pollClock.isValid() ? initialAge + pollClock.elapsed() / 1000 : -1;
}

qint64 Controller::hwinfoRemainingMs() const {
    if (!latest.valid || !pollClock.isValid())
        return 0;
    return qMax<qint64>(15000, qint64(latest.pollPeriod) * 3) - initialAge * 1000 - pollClock.elapsed();
}

bool Controller::healthy() const {
    return settings.value("sources/hwinfo", true).toBool() && hwinfoRemainingMs() > 0;
}

void Controller::updateHwinfoStatus(bool readingsChanged) {
    const auto remaining = hwinfoRemainingMs();
    if (remaining > 0 && settings.value("sources/hwinfo", true).toBool()) {
        if (!hwinfoExpiry.isActive())
            hwinfoExpiry.start(int(remaining));
    } else {
        hwinfoExpiry.stop();
    }
    // Both a stalled worker and an unchanged mapping can cross the deadline.
    // Compare with what clients last saw, not two evaluations after expiry.
    const auto current = sourceStatus();
    if (current == reportedHwinfoStatus && !readingsChanged)
        return;
    if (current != reportedHwinfoStatus) {
        reportedHwinfoStatus = current;
        log(current);
    }
    publish();
    emit sensorsChanged();
}

QString Controller::sourceStatus() const {
    if (!settings.value("sources/hwinfo", true).toBool())
        return moduleEnabled("windows") ? "HWiNFO disabled - Windows monitoring remains active" : "HWiNFO disabled";
    if (!latest.valid)
        return latest.status.isEmpty() ? QString("Waiting for the first HWiNFO sample") : latest.status;
    return healthy()
               ? QString("HWiNFO connected - %1 readings").arg(latest.readings.size())
               : "HWiNFO readings are stale: no new sensor sample is arriving. Check whether Sensors is paused, reopen Sensors or restart HWiNFO.";
}

void Controller::setMainUiPresented(bool presented) {
    if (mainUiPresented == presented)
        return;
    mainUiPresented = presented;
    uiRefreshTimer.stop();
    uiInfoValid = false;
    if (presented)
        emit uiChanged();
}

Controller::SelectionCounts Controller::countSelection(const QSet<QString> &ids, const SensorCatalog &rows) {
    SelectionCounts counts;
    for (const auto &id : ids) {
        if (id.startsWith("app_")) {
            ++counts.byModule[coreReading(id) ? "what" : "windows"];
            continue;
        }
        const auto row = rows.constFind(id);
        if (row == rows.cend())
            continue;
        const auto source = row.value().value("source").toString();
        if (source == "flux" && id.endsWith("_target"))
            ++counts.fluxTargets;
        else
            ++counts.byModule[source];
    }
    return counts;
}

int Controller::sharedSelectionCount(const SelectionCounts &counts) const {
    int total = fluxExtended() ? counts.fluxTargets : 0;
    for (auto it = counts.byModule.cbegin(); it != counts.byModule.cend(); ++it)
        if (moduleEnabled(it.key()))
            total += it.value();
    return total;
}

QVariantMap Controller::uiInfo() {
    // QML reads this property from many bindings per notification. Check the
    // selection once per refresh, not once for every control on every page.
    if (uiInfoValid)
        return cachedUiInfo;
    if (!selectionCountJob.isRunning() && (!selectedCountsValid || countedSelection != selected ||
                                           countedMetadataRevision != catalogMetadataRevision)) {
        const auto chosen = selected;
        const auto rows = catalog;
        const auto revision = catalogMetadataRevision;
        selectionCountJob.submit(
            [chosen, rows] { return countSelection(chosen, rows); },
            [this, chosen, revision](SelectionCounts counts) {
                if (chosen != selected || revision != catalogMetadataRevision) {
                    if (mainUiPresented)
                        uiRefreshTimer.start();
                    return;
                }
                countedSelection = chosen;
                countedMetadataRevision = revision;
                cachedSelectionCounts = std::move(counts);
                selectedCountsValid = true;
                uiInfoValid = false;
                if (mainUiPresented)
                    emit uiChanged();
            });
    }
    cachedUiInfo = buildInfo(sharedSelectionCount(cachedSelectionCounts));
    uiInfoValid = true;
    return cachedUiInfo;
}

QString Controller::executablePath() const {
    return QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
}

QVariantMap Controller::info() const {
    return buildInfo(sharedSelectionCount(countSelection(selected, catalog)));
}

QVariantMap Controller::buildInfo(int activeSelected) const {
    const auto obsState = currentObsData();
    const auto coretemp = readerState(coretempData, moduleEnabled("coretemp"), coretempHealthy());
    const auto nvidia = readerState(nvidiaData, moduleEnabled("nvidia"), nvidiaHealthy());
    const auto rgb = readerState(icueData, icueDirectEnabled(), icueDirectHealthy());
    const auto automation = icueAutomationState();
    const bool networkFresh = networkSampleFresh();
    // Keep the saved menu appearance. Helper text, prompts and the main window
    // no longer use these effects.
    const auto &motion = UiMotion::resolve(settings.value("ui/transition_style").toString());
    const auto filters = browserFilters();
    const auto now = QDateTime::currentDateTimeUtc();
    const auto certificate = tlsConfiguration.localCertificate();
    const auto expiry = certificate.expiryDate();
    const auto days = now.daysTo(expiry);
    QString certificateWarning;
    const bool certificateExpired = !certificate.isNull() && expiry <= now;
    if (!tlsReady && !certificateJob.isRunning())
        certificateWarning = "The Home Assistant certificate could not be loaded. "
                             "Renew it to restore the secure connection.";
    else if (certificateExpired)
        certificateWarning = "The Home Assistant certificate has expired. "
                             "Renew it and update the fingerprint in the existing Home Assistant entry.";
    else if (!certificate.isNull() && certificate.effectiveDate() > now)
        certificateWarning = "The Home Assistant certificate is not valid yet. "
                             "Check the PC's date and time before renewing it.";
    else if (!certificate.isNull() && days < 90)
        certificateWarning = QString("The Home Assistant certificate expires on %1. "
                                     "Renew it and update the fingerprint in the existing Home Assistant entry.")
                                 .arg(expiry.toLocalTime().toString("d MMM yyyy"));
    return {
        {"certificateExpiry", expiry.toString(Qt::ISODate)},
        {"certificateDays", days},
        {"certificateWarning", certificateWarning},
        {"certificateExpired", certificateExpired},
        {"certificateBusy", certificateJob.isRunning()},
        {"packaged", !packageFamily().isEmpty()},
        {"version", QCoreApplication::applicationVersion()},
        {"name", QHostInfo::localHostName()},
        {"deviceId", deviceId},
        {"addresses", cachedAddresses.join(", ")},
        {"connectionTransport", connectionTransport},
        {"connectionTls", connectionTls},
        {"connectionProgress", connectionProgress()},
        {"port", activePort},
        {"configuredPort", settings.value("port", activePort)},
        {"fingerprint", fingerprint},
        {"server", serverStatus},
        {"running", server.isListening()},
        {"settingsStatus", settingsStatus},
        {"discovery", discoveryStatus},
        {"clients", clientCount},
        {"healthy", healthy()},
        {"moduleIssues", moduleIssues()},
        {"wifiIssue", moduleEnabled("windows") && sourceOptions()["wifi"].toBool() ? wifiIssue : QString{}},
        {"architecture", Architecture::name()},
        {"unavailableModules", Architecture::unavailableModules()},
        {"status", sourceStatus()},
        {"age", age()},
        {"selected", activeSelected},
        {"sharingLimitNotice", selected.size() > PublishingPolicy::maximumWireReadings
            ? tr("%1 readings are selected across all modules. Each Home Assistant connection receives the first "
                 "%2 matching readings in catalogue order. Entity cleanup is paused until the full selection fits.")
                  .arg(QLocale().toString(selected.size()), QLocale().toString(PublishingPolicy::maximumWireReadings))
            : QString{}},
        {"total", catalog.size() + 7 + coreRegistry().size()},
        {"windowsHealthy", windowsHealthy()},
        {"sources", sourceOptions().toVariantMap()},
        {"audioMeterInterval", qBound(200, settings.value("sources/audio_level_ms", 500).toInt(), 2000)},
        {"hwinfoEnabled", settings.value("sources/hwinfo", true).toBool()},
        {"browserQuery", filters.value("query", "")},
        {"browserSource", filters.value("source", "all")},
        {"browserSelected", filters.value("selected", false).toBool()},
        {"browserUnshared", filters.value("unshared", false).toBool()},
        {"browserFavourites", filters.value("favourites", false).toBool()},
        {"license", settings.value("license", "unknown")},
        {"startup", startupActive},
        {"startupAvailable", !isolatedProfile && StartupRegistration::supported()},
        {"isolatedProfile", isolatedProfile},
        {"startupBusy", startupBusy},
        {"startMinimised", settings.value("start_minimised", false).toBool()},
        {"icueDirectEnabled", settings.value("modules/icue/direct", true).toBool()},
        {"icueAutomationEnabled", settings.value("modules/icue/automation", false).toBool()},
        {"icueAutomationControl", settings.value("modules/icue/automationControl", false).toBool()},
        {"icueAutomationStatus", automation["status"].toString()},
        {"icueAutomationTelemetryStatus", automationData["telemetry_status"].toString()},
        {"obsEnabled", moduleEnabled("obs")},
        {"obsConnected", obsState["connected"].toBool()},
        {"obsStatus", obsState["status"].toString()},
        {"obsPort", settings.value("modules/obs/port",4455).toInt()},
        {"obsHasPassword", settings.contains("modules/obs/password")},
        {"obsPollMs", settings.value("modules/obs/poll_ms",2000).toInt()},
        {"networkEnabled", moduleEnabled("network")},
        {"networkConnected", networkHealthy()},
        {"networkStatus", networkClock.isValid() && !networkFresh
                              ? tr("Network readings have stopped updating.") : networkData["status"].toString()},
        {"networkPollMs", settings.value("modules/network/poll_ms",10000).toInt()},
        {"networkAdapter", networkFresh ? networkData["adapter"].toString() : QString{}},
        {"networkAddress", networkFresh ? networkData["address"].toString() : QString{}},
        {"networkGateway", networkFresh ? networkData["gateway"].toString() : QString{}},
        {"networkDns", networkFresh ? networkData["dns"].toString() : QString{}},
        {"networkResult", probeData["status"].toString()},
        {"networkBusy", probeBusy},
        {"coretempEnabled", moduleEnabled("coretemp")},
        {"coretempConnected", coretemp["connected"].toBool()},
        {"coretempStatus", coretemp["status"].toString("Connecting…")},
        {"coretempPollMs", coretempTimer.interval()},
        {"fluxEnabled", moduleEnabled("flux")},
        {"fluxListening", fluxReceiver.isListening()},
        {"fluxCanRetry", fluxCanRetry()},
        {"fluxFeedIssue", fluxFeedIssue()},
        {"fluxConnected", fluxConnected()},
        {"fluxStatus", fluxStatus()},
        {"fluxUrl", fluxReceiver.url()},
        {"fluxPort", fluxPort()},
        {"fluxHeartbeat", fluxHeartbeat()},
        {"fluxExtended", fluxExtended()},
        {"fluxLocalControl", fluxPermitted("local_control")},
        {"fluxHaControl", fluxPermitted("ha_control")},
        {"fluxCloudControl", fluxPermitted("ha_control") && fluxPermitted("cloud_control")},
        {"fluxControlsAvailable", fluxControlsAvailable()},
        {"fluxControlsStatus", fluxControlsStatus()},
        {"fluxControlBusy", fluxControlBusy},
        {"fluxSchedule", fluxSchedule()},
        {"nvidiaEnabled", moduleEnabled("nvidia")},
        {"nvidiaConnected", nvidia["connected"].toBool()},
        {"nvidiaStatus", nvidia["status"].toString("Connecting…")},
        {"nvidiaPollMs", nvidiaTimer.interval()},
        {"icueConnected", rgb["connected"].toBool()},
        {"icueAutomationConnected", automation["connected"].toBool()},
        {"animationsEnabled", settings.value("ui/animations", true).toBool()},
        {"transitionStyle", motion.id},
        {"transitionMode", motion.mode},
        {"refractionStrength", qBound(0, settings.value("ui/refraction_strength", 100).toInt(), 150)},
        {"appControlEnabled", settings.value("controls/what", false).toBool()},
        {"diagnosticLogging", settings.value("diagnostics/logging", false).toBool()},
        {"crashDumps", crashDumpsEnabled()},
        {"diagnosticPolicyError", diagnosticPolicyError},
        {"windowAnimationsEnabled", settings.value("ui/window_animations", true).toBool()},
        {"icueEnabled", moduleEnabled("icue")},
        {"icueControl", settings.value("modules/icue/control", false).toBool()},
        {"icueStatus", rgb["status"].toString()},
        {"windowsEnabled", moduleEnabled("windows")},
        {"controlPermissions", controlPermissions().toVariantMap()},
        {"hwinfoCheckMs", hwinfoIntervalMs},
        {"sampleSeconds", sampleTimer.interval() / 1000.0},
        {"publishSeconds", publishTimer.interval() / 1000},
        {"publishingPreset", settings.value("publishingPreset")},
        {"publishingNormalMs", settings.value("publishingNormalMs", 1000)},
        {"publishingHighMs", settings.value("publishingHighMs", 100)},
        {"testMode", testMode},
        {"startupNotice", settings.value("startup_notice", true).toBool()}};
}

QVariantList Controller::sensors() const {
    QVariantList result;
    for (const auto &value : allReadings()) {
        auto row = value.toObject().toVariantMap();
        const bool diagnostic = AppUsage::automaticDiagnostic(row["id"].toString());
        if (diagnostic) row["automaticDiagnostic"] = true;
        row["enabled"] = diagnostic || selected.contains(row["id"].toString());
        const auto policy = publishingPolicies[row["id"].toString()].toObject().toVariantMap();
        row["shareScope"] = diagnostic ? 3 : row["enabled"].toBool() ? policy.value("scope", 1).toInt() : 0;
        row["highFrequency"] = !diagnostic && policy.value("high", false).toBool();
        row["decimals"] = policy.value("decimals", -1);
        row["favourite"] = favourites.contains(row["id"].toString());
        result.append(row);
    }
    return result;
}

void Controller::sample() {
    sampleHwinfo();
    sampleWindows();
}

void Controller::updateHwinfoTimer() {
    hwinfoTimer.setInterval(hwinfoIntervalMs);
    if (!testMode && settings.value("sources/hwinfo", true).toBool()) {
        if (!hwinfoTimer.isActive())
            hwinfoTimer.start();
    } else {
        hwinfoTimer.stop();
    }
}

void Controller::adjustHwinfoPolling(bool mappingUnavailable) {
    // A missing mapping can stay absent all day. Resume the configured polling
    // speed as soon as it opens, including on a manually requested refresh.
    const int interval = mappingUnavailable ? qBound(1000, hwinfoTimer.interval() * 2, 30000) : hwinfoIntervalMs;
    if (hwinfoTimer.interval() != interval)
        hwinfoTimer.setInterval(interval);
}

void Controller::sampleHwinfo() {
    if (windowsSuspended) return;
    if (settings.value("sources/hwinfo", true).toBool()) {
        if (!hwinfoJob.isRunning()) {
            lastHwinfoAttempt = QDateTime::currentDateTimeUtc();
            const auto generation = collectionGeneration;
            hwinfoJobGeneration = generation;
            const bool testing = testMode;
            const auto previousReadings = latest.readings;
            const bool wasValid = latest.valid;
            const auto prepare = prepareReadingsUpdate("hwinfo");

            struct PollResult {
                HwinfoSnapshot snapshot;
                std::optional<ReadingsUpdate> update;
                bool changed;
            };

            hwinfoJob.submit(
                [testing, previousReadings, wasValid, prepare] {
                    thread_local HwinfoReader cachedReader;
                    auto snapshot = cachedReader.read(testing);
                    const bool changed = previousReadings != snapshot.readings || wasValid != snapshot.valid;
                    std::optional<ReadingsUpdate> update;
                    if (changed && snapshot.valid)
                        update = prepare(snapshot.readings);
                    return PollResult{std::move(snapshot), std::move(update), changed};
                },
                [this, generation](PollResult result) {
                    if (generation != collectionGeneration) {
                        hwinfoJob.post([result = std::move(result)] {});
                        return;
                    }
                    const bool readingsChanged = result.changed;
                    std::swap(latest, result.snapshot);
                    if (!testMode)
                        adjustHwinfoPolling(latest.mappingUnavailable);
                    if (latest.valid) {
                        lastHwinfoSuccess = QDateTime::currentDateTimeUtc();
                        if (result.update)
                            applyReadingsUpdate("hwinfo", *result.update);
                        if (latest.pollTime != lastPoll || !pollClock.isValid()) {
                            lastPoll = latest.pollTime;
                            initialAge = qMax(qint64(0), QDateTime::currentSecsSinceEpoch() - lastPoll);
                            pollClock.restart();
                            hwinfoExpiry.stop();
                        }
                    }
                    updateHwinfoStatus(readingsChanged);
                    // The old snapshot and catalogue pages can contain thousands of rows.
                    hwinfoJob.post([result = std::move(result)] {});
                });
        }
    } else {
        latest.valid = false;
        latest.status = "Disabled";
        updateHwinfoStatus();
    }
}

void Controller::unshareReading(const QString &id) {
    selected.remove(id);
    dormantNetworkSelection.remove(id);
    // Media controls can carry a copy without a sensor row. Drives can be
    // rediscovered after a restore. Both need a persistent, explicit opt-out.
    const bool autoDrive = id.startsWith("win_disk_") && (id.endsWith("_connected") || id.endsWith("_percent"));
    if (!autoDrive && !isMediaControlId(id))
        return;
    auto policy = sensorPolicyForEdit(id);
    policy["scope"] = 0;
    settings.setValue("publishing/" + id, policy.toVariantMap());
    publishingPolicies[id] = policy;
}

void Controller::restoreSharingScope(const QString &id) {
    auto policy = publishingPolicies.value(id).toObject();
    if (policy.contains("scope") && policy.value("scope").toInt() == 0) {
        policy["scope"] = 1;
        settings.setValue("publishing/" + id, policy.toVariantMap());
        publishingPolicies[id] = policy;
    }
}

QJsonObject Controller::sensorPolicyForEdit(const QString &id) const {
    auto policy = publishingPolicies.value(id).toObject();
    // Selection gates the reading. Media controls independently use the
    // default local scope even when the sensor itself hasn't been selected.
    if (!policy.contains("scope"))
        policy["scope"] = 1;
    if (!policy.contains("high"))
        policy["high"] = false;
    if (!policy.contains("decimals"))
        policy["decimals"] = -1;
    return policy;
}

void Controller::saveReadingSelection() {
    // The profile records user intent, including temporarily unplugged adapters.
    auto ids = selected.values();
    ids.append(dormantNetworkSelection.values());
    settings.setValue("selected", ids);
}

void Controller::persistSelection(bool sharingChanged) {
    // Precision and fast-mode edits change browser rows without advancing snapshotEpoch.
    ++browserPublishingRevision;
    networkPrunePending = !missingNetworkReadings.isEmpty();
    if (sharingChanged) {
        saveReadingSelection();
        settings.setValue("selection_initialized", true);
        settings.setValue("windows_selection_initialized", true);
        log(QString("Sensor sharing selection saved: %1 readings selected").arg(selected.size()));
    }
    scheduleSettingsFlush();
    emit deliveryChanged();
    emit sensorsChanged();
    if (sharingChanged)
        publishPolicy();
    else
        publish(); // Timing edits preserve pending readings on unrelated sensors.
    if (browserVisible && !browserInteracting)
        refreshBrowserAsync();
}

void Controller::setSensorFast(const QString &id, bool enabled) {
    setSensorSharing(id, 4, enabled);
}

void Controller::setSensorPublishing(const QString &id, int scope, bool high, int decimals) {
    if (AppUsage::automaticDiagnostic(id) || scope < 0 || scope > 3 || decimals < -1 || decimals > 6)
        return;
    const QSet<QString> requested{id};
    if (!catalog.contains(id) && allReadings(&requested).isEmpty())
        return;
    auto policy = sensorPolicyForEdit(id);
    const bool sharingChanged = policy.value("scope").toInt() != scope || selected.contains(id) != (scope != 0);
    policy["scope"] = scope;
    policy["high"] = high;
    policy["decimals"] = decimals;
    settings.setValue("publishing/" + id, policy.toVariantMap());
    publishingPolicies[id] = policy;
    if (scope)
        selected.insert(id);
    else
        selected.remove(id);
    persistSelection(sharingChanged);
}

void Controller::setPublishingIntervals(int normalMs, int highMs) {
    setPublishingPreset("custom", normalMs, highMs);
}

QVariantMap Controller::publishingPresetInfo(const QString &preset) const {
    if (!DeliveryRates::validPreset(preset))
        return {};
    const auto rates = DeliveryRates::forPreset(preset, settings.value("publishingNormalMs", 1000).toInt(),
                                               settings.value("publishingHighMs", 100).toInt());
    return {{"normalMs", rates.normalMs}, {"highMs", rates.highMs}, {"coreMs", rates.coreMs},
            {"memoryMs", rates.memoryMs}, {"storageMs", rates.storageMs}, {"maxWaitMs", rates.maxWaitMs}};
}

bool Controller::setPublishingPreset(const QString &preset, int normalMs, int highMs) {
    if (!DeliveryRates::validPreset(preset) || (preset == "custom" &&
        (normalMs < 100 || normalMs > 60000 || highMs < 50 || highMs > normalMs)))
        return false;
    const auto rates = DeliveryRates::forPreset(preset, normalMs, highMs);
    settings.setValue("publishingPreset", preset);
    settings.setValue("publishingNormalMs", rates.normalMs);
    settings.setValue("publishingHighMs", rates.highMs);
    scheduleSettingsFlush();
    emit deliveryChanged();
    publish();
    return true;
}

QVariantMap Controller::sensorDelivery(const QString &id) const {
    if (AppUsage::automaticDiagnostic(id)) return {};
    auto row = catalog.value(id);
    if (row.isEmpty() && id.startsWith("app_")) {
        const QSet<QString> wanted{id};
        const auto rows = allReadings(&wanted);
        if (!rows.isEmpty())
            row = rows.first().toObject();
    }
    if (row.value("kind") != "number")
        return {};
    const auto preset = settings.value("publishingPreset").toString();
    const auto rates = DeliveryRates::forPreset(preset, settings.value("publishingNormalMs", 1000).toInt(),
                                               settings.value("publishingHighMs", 100).toInt());
    const auto policy = publishingPolicies.value(id).toObject();
    const auto rule = SensorDelivery::resolve(row, policy, rates, DeliveryRates::automatic(preset));
    return {{"intervalMs", policy.value("intervalMs").toInt(0)},
            {"threshold", policy.value("threshold").toDouble(-1)},
            {"maxWaitMs", policy.value("maxWaitMs").toInt(-1)},
            {"effectiveIntervalMs", rule.intervalMs}, {"effectiveThreshold", rule.threshold},
            {"effectiveMaxWaitMs", rule.maxWaitMs}};
}

bool Controller::setSensorDelivery(const QString &id, int intervalMs, double threshold, int maxWaitMs) {
    if (!SensorDelivery::validOverrides(intervalMs, threshold, maxWaitMs) || sensorDelivery(id).isEmpty())
        return false;
    // Edits must never select an unshared sensor or change its local/cloud scope.
    auto policy = sensorPolicyForEdit(id);
    auto setOverride = [&](const QString &key, double value, double inherited) {
        if (value == inherited)
            policy.remove(key);
        else
            policy.insert(key, value);
    };
    setOverride("intervalMs", intervalMs, 0);
    setOverride("threshold", threshold, -1);
    setOverride("maxWaitMs", maxWaitMs, -1);
    settings.setValue("publishing/" + id, policy.toVariantMap());
    publishingPolicies.insert(id, policy);
    networkPrunePending = !missingNetworkReadings.isEmpty();
    scheduleSettingsFlush();
    emit deliveryChanged();
    publish();
    return true;
}

void Controller::setSensorEnabled(const QString &id, bool enabled) {
    if (id.isEmpty() || id.size() > 512 || AppUsage::automaticDiagnostic(id))
        return;
    if (enabled) {
        // Ignore a click from an old browser row after its adapter was retired.
        if (id.startsWith("win_net_") && !catalog.contains(id))
            return;
        restoreSharingScope(id);
        selected.insert(id);
    } else
        unshareReading(id);
    persistSelection();
}

void Controller::selectSensors(const QString &mode) {
    if (mode != "all" && mode != "recommended" && mode != "none")
        return;
    auto previous = selected;
    if (mode == "none") {
        // Unshare All also covers media values sent without a sensor entity.
        for (auto it = catalog.cbegin(); it != catalog.cend(); ++it)
            if (isMediaControlId(it.key()))
                previous.insert(it.key());
    }
    if (mode != "all") {
        dormantNetworkSelection.clear();
        selected.clear();
    }
    if (mode != "none") {
        const auto permitted = captureBrowserInput(true)().rows;
        // Older catalogues persisted broad "CPU Package" matches, including
        // power limits. Use the wizard's current ranking on explicit reselection.
        QSet<QString> hardware, retired;
        if (mode == "recommended") {
            retired = retiredRecommendations(historicalReadingIds, wizardOfflineReadingIds);
            const auto groups = suggestedReadings(permitted, reportedReadingIds.value("hwinfo"), retired);
            for (const auto &entry : groups.value("hwinfo").toList())
                hardware.insert(entry.toMap().value("id").toString());
        }
        for (const auto &value : permitted) {
            const auto r = value.toMap();
            const auto id = r["id"].toString();
            if (AppUsage::automaticDiagnostic(id) || r["controlOnly"].toBool())
                continue;
            if (mode == "recommended") {
                if (retired.contains(id))
                    continue;
                if (!(r["source"] == "hwinfo" ? hardware.contains(id) : r["recommended"].toBool()))
                    continue;
            }
            selected.insert(id);
            restoreSharingScope(id);
        }
    }
    for (const auto &id : previous)
        if (!selected.contains(id))
            unshareReading(id);
    persistSelection();
}

void Controller::saveSettings(double sampling, int publishing, int port, const QString &license,
                              bool startupEnabled) {
    settings.setValue("sample_seconds", qBound(0.5, sampling, 60.0));
    settings.setValue("publish_seconds", qBound(1, publishing, 300));
    settings.setValue("license",
                      QStringList{"unknown", "free", "pro"}.contains(license) ? license : "unknown");
    if (!testMode && !startupBusy && startupEnabled != startupActive)
        refreshStartup(startupEnabled);
    sampleTimer.setInterval(qBound(0.5, sampling, 60.0) * 1000);
    publishTimer.setInterval(qBound(1, publishing, 300) * 1000);
    saveApiPort(port);
}

void Controller::saveHeartbeat(int seconds) {
    seconds = qBound(1, seconds, 300);
    settings.setValue("publish_seconds", seconds);
    settings.sync();
    publishTimer.setInterval(seconds * 1000);
    emit changed();
    publish();
}

void Controller::saveApiPort(int port) {
    port = qBound(1024, port, 65535);
    const auto oldPort = activePort;
    const bool wasRunning = server.isListening();
    bool portAccepted = true;
    if (server.isStarting() && port != configuredPort()) {
        // Keep the last working port available until the pending bind completes.
        settingsStatus = tr("Sharing is starting. Try applying port %1 again in a moment.").arg(port);
        portAccepted = false;
    } else if (fluxReceiver.isListening() && port == fluxPort()) {
        settingsStatus = tr("Port %1 is in use by f.lux. Choose a different API port.").arg(port);
        portAccepted = false;
    } else if (wasRunning && port != oldPort) {
        QTcpServer probe;
        if (!probe.listen(testMode ? QHostAddress::LocalHost : QHostAddress::Any, quint16(port))) {
            settingsStatus =
                tr("Port %1 is unavailable. Sharing is still running on port %2.")
                    .arg(port)
                    .arg(oldPort);
            portAccepted = false;
        } else {
            probe.close();
            stopService();
            settings.setValue("port", port);
            if (!startService()) {
                settings.setValue("port", oldPort);
                const bool restored = startService();
                settingsStatus =
                    restored
                        ? QString("Could not use port %1. Restored port %2.").arg(port).arg(oldPort)
                        : "Could not restart the server. Check Diagnostics, choose another port and Start.";
                portAccepted = false;
            }
        }
    }
    if (portAccepted) {
        settings.setValue("port", port);
        if (!wasRunning && !server.isStarting() && port != oldPort) {
            activePort = port;
            emit lanEndpointChanged();
        }
        if (server.isStarting())
            settingsStatus = tr("Starting sharing on port %1…").arg(port);
        else if (port != oldPort && wasRunning)
            settingsStatus = tr("Port %1 applied. Reconfigure this PC's port in Home Assistant.").arg(port);
        else
            settingsStatus = "Settings saved and applied";
    } else {
        emit apiPortChangeFailed(port, settingsStatus);
    }
    settings.sync();
    log(settingsStatus);
    emit changed();
    publish();
}

void Controller::copyPairing() {
    const auto id = defaultInstallationId();
    if (!id.isEmpty())
        copyInstallationPairing(id);
}

void Controller::copyToken() {
    const auto id = defaultInstallationId();
    if (!id.isEmpty())
        copyInstallationToken(id);
}

bool Controller::copyFingerprint() {
    if (fingerprint.isEmpty())
        installationFailure = "The certificate fingerprint is not available yet.";
    else if (copyTextToClipboard(fingerprint))
        return true;
    else
        installationFailure = "Windows could not copy the certificate fingerprint to the clipboard. Try again.";
    emit installationsChanged();
    return false;
}

void Controller::renewCertificate() {
    if (certificateJob.isRunning())
        return;
    const auto path = directory;
    const bool testing = testMode;
    certificateJob.submit(
        [path, testing] {
            try {
                auto identity = TlsIdentity::renew(path, testing);
                return qMakePair(identity, QString());
            } catch (const std::exception &e) {
                return qMakePair(TlsIdentity{QSslCertificate(), QSslKey(), QString()},
                                 QString::fromUtf8(e.what()));
            }
        },
        [this](QPair<TlsIdentity, QString> result) {
            if (!result.second.isEmpty()) {
                log("Certificate renewal failed: " + result.second);
                settingsStatus = result.second;
                emit changed();
                emit certificateRenewalFinished(false, settingsStatus);
                return;
            }
            // Respect the current service preference, including a startup that
            // could not listen because loading the previous identity failed.
            const bool shouldRun = settings.value("service_enabled", true).toBool();
            if (server.isListening() || server.isStarting())
                stopService();
            tlsConfiguration.setLocalCertificate(result.first.certificate);
            tlsConfiguration.setPrivateKey(result.first.key);
            tlsConfiguration.setProtocol(QSsl::TlsV1_2OrLater);
            tlsConfiguration.setPeerVerifyMode(QSslSocket::VerifyNone);
            fingerprint = result.first.fingerprint;
            emit lanEndpointChanged();
            tlsReady = true;
            server.configure(deviceId, token, tlsConfiguration);
            if (shouldRun)
                startService();
            settingsStatus = "Certificate renewed. Update the certificate fingerprint in Home Assistant; "
                             "token and PC identity are unchanged.";
            log(settingsStatus);
            emit changed();
            emit certificateRenewalFinished(true, settingsStatus);
        });
    emit changed();
}

void Controller::log(const QString &message) {
    const auto module = DiagnosticReport::moduleForMessage(message);
    logLines.append(QDateTime::currentDateTime().toString(Qt::ISODate) +
                    QString(" [WHAT][%1][PID %2] ").arg(module).arg(GetCurrentProcessId()) + message);
    emit activityRecorded(module, message);
    qInfo().noquote() << logLines.last();
    while (logLines.size() > 500)
        logLines.removeFirst();
    emit logChanged();
}

void Controller::workerStatus(const QString &name, const QString &error) {
    const auto previous = workerErrors.value(name);
    if (previous == error)
        return;
    if (error.isEmpty()) {
        workerErrors.remove(name);
        log(name + " recovered");
    } else {
        workerErrors[name] = error;
        log(name + " failed: " + error);
    }
    emit changed();
}

void Controller::openDiagnosticFolder() {
    const auto folder = directory + "/diagnostics";
    QDir().mkpath(folder);
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

void Controller::prepareDiagnosticReport() {
    if (reportBusy)
        return;
    reportBusy = true;
    reportText.clear();
    emit diagnosticReportChanged();
    const auto readings = captureReadings();
    const auto details = captureDiagnostics(false);
    const auto versions = captureDiagnosticVersions();
    const auto selected = this->selected;
    QSet<QString> enabledSources;
    for (auto source : {"what", "windows", "hwinfo", "icue", "beacn", "voicemeeter", "obs", "network", "coretemp", "flux", "nvidia", "wallpaper", "custom"})
        if (moduleEnabled(source))
            enabledSources.insert(source);
    const bool directEnabled = icueDirectEnabled(), automationEnabled = icueAutomationEnabled();
    const auto icueData = this->icueData, automationData = this->automationData,
               displayInfo = this->displayInfo;
    // Do not enumerate arbitrary settings. An extension may store a numeric secret or identifier.
    QJsonObject safeSettings;
    auto includeSetting = [&](const QString &key) {
        const auto value = QJsonValue::fromVariant(settings.value(key));
        if (value.isBool() || value.isDouble())
            safeSettings[key] = value;
    };
    for (const auto *key : {"port", "sample_seconds", "publish_seconds", "hwinfo_check_ms", "ui/animations",
                            "sources/audio_level_ms", "modules/beacn/backend/verboseLogging",
                            "modules/coretemp/poll_ms", "modules/network/poll_ms", "modules/nvidia/poll_ms",
                            "modules/obs/poll_ms", "modules/obs/port", "modules/desktop/open_on_start",
                            "modules/desktop/windowed", "modules/haweb/scale", "modules/flux/port",
                            "modules/flux/extended", "modules/flux/heartbeat", "modules/flux/local_control",
                            "modules/flux/ha_control", "modules/flux/cloud_control", "modules/icue/direct",
                            "modules/icue/automation", "modules/icue/automationControl", "modules/icue/control",
                            "modules/windows/displays", "modules/windows/ddc", "modules/windows/ddc_cloud",
                            "modules/windows/lighting", "modules/windows/lighting_cloud", "modules/wallpaper/share_path"})
        includeSetting(key);
    for (const auto &source : sourceOptions().keys())
        includeSetting("sources/" + source);
    for (const auto *module : {"beacn", "coretemp", "custom", "desktop", "flux", "haweb", "icue", "network",
                               "nvidia", "obs", "voicemeeter", "wallpaper", "windows"})
        includeSetting(QString("modules/%1/enabled").arg(module));
    for (const auto *module : {"beacn", "custom", "voicemeeter", "wallpaper"}) {
        includeSetting(QString("modules/%1/control").arg(module));
        includeSetting(QString("modules/%1/cloud").arg(module));
    }
    QJsonArray privacy{token,
                       fingerprint,
                       deviceId,
                       directory,
                       QCoreApplication::applicationFilePath(),
                       qEnvironmentVariable("USERNAME"),
                       qEnvironmentVariable("COMPUTERNAME"),
                       qEnvironmentVariable("USERPROFILE"),
                       settings.value("remote/url").toString()};
    for (const auto &value : settings.value("connections/installations").toList()) {
        const auto row = value.toMap();
        const auto broker = row.value("mqtt").toMap();
        privacy.append(broker.value("username").toString());
        privacy.append(broker.value("host").toString());
        privacy.append(QUrl(row.value("url").toString()).host());
    }
    for (auto item : nvidiaData["devices"].toArray())
        privacy.append(item.toObject()["uuid"]);
    QJsonObject state{{"Core Temp enabled", moduleEnabled("coretemp")},
                      {"Core Temp", readerState(coretempData, moduleEnabled("coretemp"), coretempHealthy()).value("status")},
                      {"f.lux enabled", moduleEnabled("flux")},
                      {"f.lux", fluxStatus()},
                      {"HWiNFO", sourceStatus()},
                      {"Windows enabled", moduleEnabled("windows")},
                      {"iCUE enabled", moduleEnabled("icue")},
                      {"iCUE SDK", readerState(icueData, icueDirectEnabled(), icueDirectHealthy()).value("status")},
                      {"iCUE Automation", icueAutomationState().value("status")},
                      {"NVIDIA enabled", moduleEnabled("nvidia")},
                      {"NVIDIA", readerState(nvidiaData, moduleEnabled("nvidia"), nvidiaHealthy()).value("status")},
                      {"WebSocket", serverStatus},
                      {"Home Assistant clients", clientCount},
                      {"Home Assistant", connectionProgress().value("detail").toString()}};
    QJsonObject snapshot{
        {"system", QJsonObject{{"WHAT version", QCoreApplication::applicationVersion()},
                               {"Qt version", qVersion()},
                               {"OS", QSysInfo::prettyProductName()},
                               {"kernel", QSysInfo::kernelVersion()},
                               {"architecture", QSysInfo::currentCpuArchitecture()},
                               {"generated", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}}},
        {"state", state},
        {"settings", safeSettings},
        {"private", privacy},
        {"logs", QJsonArray::fromStringList(logLines)}};
    reportJob.onStatus = [this](QString error) {
        if (!error.isEmpty()) {
            reportBusy = false;
            reportText = "Report generation failed. Try again.";
            emit diagnosticReportChanged();
        }
    };
    // Everything below is a local copy taken on the GUI thread; the explicit list
    // keeps member state (several members share these names) out of the worker.
    reportJob.submit(
        [readings, enabledSources, directEnabled, automationEnabled, selected, icueData, automationData,
         displayInfo, snapshot, details, versions] {
            QJsonArray rows;
            for (auto value : readings()) {
                auto row = value.toObject();
                rows.append(QJsonObject{
                    {"source", row["source"]},
                    {"group", row["group"]},
                    {"name", row["name"]},
                    {"unit", row["unit"]},
                    {"available", row["available"]},
                    {"shared",
                     (row.value("source") == "icue"
                          ? (row.value("icueAutomation").toBool() ? automationEnabled : directEnabled)
                          : enabledSources.contains(row.value("source").toString())) &&
                         selected.contains(row["id"].toString())}});
            }
            QJsonArray devices;
            for (auto item : icueData["devices"].toArray()) {
                auto d = item.toObject();
                devices.append(QJsonObject{{"module", "iCUE RGB SDK"},
                                           {"model", d["model"]},
                                           {"LED count", d["leds"].toArray().size()},
                                           {"topology", d["topology_status"]}});
            }
            for (auto item : automationData["controls"].toArray()) {
                auto d = item.toObject();
                devices.append(QJsonObject{
                    {"module", "iCUE Automation control"}, {"name", d["name"]}, {"kind", d["kind"]}});
            }
            for (auto item : displayInfo["monitors"].toArray()) {
                auto d = item.toObject();
                devices.append(QJsonObject{{"module", "Windows display"},
                                           {"name", d["name"]},
                                           {"connected", d["connected"]},
                                           {"width", d["width"]},
                                           {"height", d["height"]}});
            }
            auto report = snapshot;
            report["readings"] = rows;
            report["devices"] = devices;
            report["details"] = details();
            report["versions"] = versions();
            return DiagnosticReport::build(report);
        },
        [this](QString text) {
            reportText = text;
            reportBusy = false;
            emit diagnosticReportChanged();
        });
}

void Controller::copyLogSnapshot(const QString &text) {
    QApplication::clipboard()->setText(text);
}

void Controller::saveLogSnapshot(const QString &text) {
    if (savingDiagnostic)
        return;
    const QPointer<Controller> guard(this);
    const auto snapshot = text;
    const auto path = QFileDialog::getSaveFileName(nullptr, "Save WHAT activity log", "what-activity.txt",
                                                   "Text files (*.txt)");
    if (guard) writeDiagnosticFile(path, snapshot, DiagnosticFile::Activity);
}

void Controller::exportLogs() {
    if (savingDiagnostic || reportBusy || reportText.isEmpty())
        return;
    const QPointer<Controller> guard(this);
    const auto snapshot = reportText;
    const auto path = QFileDialog::getSaveFileName(nullptr, "Export WHAT diagnostic report",
                                                   "what-diagnostics.txt", "Text files (*.txt)");
    if (guard) writeDiagnosticFile(path, snapshot, DiagnosticFile::Report);
}

void Controller::writeDiagnosticFile(const QString &path, const QString &snapshot, DiagnosticFile kind) {
    if (path.isEmpty() || savingDiagnostic)
        return;
    savingDiagnostic = true;
    emit diagnosticSavingChanged();
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, kind] {
        const bool saved = !watcher->isCanceled() && watcher->result();
        watcher->deleteLater();
        savingDiagnostic = false;
        emit diagnosticSavingChanged();
        const bool report = kind == DiagnosticFile::Report;
        if (!saved) log(report ? "Diagnostic export failed" : "Activity log export failed");
        emit diagnosticSaveResult(saved, saved
            ? (report ? "Diagnostic report saved." : "Activity log saved.")
            : (report ? "Could not save the diagnostic report. Try another folder."
                      : "Could not save the activity log. Try another folder."));
    });
    // A network destination may pause in open, write or commit. Preserve the
    // original preview through all three operations without holding the GUI.
    const auto desktopDirectory = QFileInfo(settings.fileName()).absolutePath() + "/desktop";
    watcher->setFuture(QtConcurrent::run([path, snapshot, desktopDirectory] {
        if (ExportDestination::isWorkingFile(path, desktopDirectory)) return false;
        const auto bytes = snapshot.toUtf8();
        QSaveFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
    }));
}

QString Controller::uiDiagnostics() {
    if (diagnosticsDirty && !diagnosticsJob.isRunning()) {
        diagnosticsDirty = false;
        diagnosticsJob.submit(captureDiagnostics(), [this](QString text) {
            cachedDiagnostics = text;
            emit diagnosticsChanged();
        });
    }
    return cachedDiagnostics;
}

QString Controller::diagnostics() const {
    return captureDiagnostics()();
}

std::function<QJsonObject()> Controller::captureDiagnosticVersions() const {
    const auto files = beacnData.value("installation").toMap();
    const QMap<QString, QString> paths{
        {"BEACN app", beacnData.value("exe_path", files.value("appPath")).toString()},
        {"BEACN driver", beacnData.value("dll_path", files.value("driverPath")).toString()},
        {"Wallpaper Engine app", wallpaperData["executable"].toString()},
        {"NVIDIA NVML library", nvidiaData["library"].toString()},
        {"iCUE SDK client", QCoreApplication::applicationDirPath() + "/helpers/iCUESDK.x64_2019.dll"},
        {"Windows helper", QCoreApplication::applicationDirPath() + "/helpers/WHAT.WindowsHelper.exe"}};
    QJsonObject versions{{"BEACN API", beacnData.value("api_version").toString()},
                         {"BEACN mixer", beacnData.value("mixer_version").toString()},
                         {"f.lux app", fluxProbeData.value("version")},
                         {"iCUE app", icueData["app_version"]},
                         {"iCUE SDK client", icueData["sdk_version"]},
                         {"iCUE SDK server", icueData["server_version"]},
                         {"iCUE Automation server", automationData["version"]},
                         {"Core Temp shared memory", coretempData["shared_memory_version"]},
                         {"NVIDIA driver", nvidiaData["driver_version"]},
                         {"WebView2 Runtime", homeAssistantWeb->diagnostics()["runtime"].toString()}};
    return [paths, versions]() mutable {
        const auto installed = SoftwareVersions::installed(paths);
        for (auto it = installed.begin(); it != installed.end(); ++it)
            if (versions[it.key()].toVariant().toString().isEmpty())
                versions[it.key()] = it.value();
        for (auto label : {"BEACN app", "BEACN driver", "BEACN API", "BEACN mixer", "HWiNFO app", "f.lux app",
                           "Core Temp app", "Core Temp shared memory", "NVIDIA driver", "NVIDIA NVML library",
                           "iCUE app", "iCUE SDK client", "iCUE SDK server", "iCUE Automation server",
                           "Wallpaper Engine app", "Windows helper", "WebView2 Runtime"}) {
            const auto version = versions[label].toVariant().toString();
            versions[label] = version.isEmpty() ? "Not reported" : version;
        }
        return versions;
    };
}

std::function<QString()> Controller::captureDiagnostics(bool includeVersions) const {
    const auto catalog = this->catalog;
    const auto latest = this->latest;
    const auto selected = this->selected;
    const auto workerErrors = this->workerErrors;
    const auto nvidiaData = this->nvidiaData;
    const auto directory = this->directory, serverStatus = this->serverStatus;
    const auto lastHwinfoAttempt = this->lastHwinfoAttempt, lastHwinfoSuccess = this->lastHwinfoSuccess;
    const bool hwinfoReady = healthy(), hwinfoEnabled = settings.value("sources/hwinfo", true).toBool();
    const auto windows = readerState({{"connected", windowsClock.isValid()},
                                      {"status", windowsClock.isValid() ? "Has samples" : "No samples"}},
                                     moduleEnabled("windows"), windowsHealthy());
    const auto automation = icueAutomationState();
    const auto status = sourceStatus();
    const auto ageSeconds = age();
    const auto inventoryAge = inventoryClock.isValid() ? inventoryClock.elapsed() / 1000 : -1;
    const bool inventoryBusy = inventoryJob.isRunning();
    auto lastSample = [](const QElapsedTimer &clock) -> QJsonValue {
        return clock.isValid() ? QJsonValue(clock.elapsed() / 1000.0) : QJsonValue();
    };
    auto module = [&](const char *key, QJsonObject data, bool busy, const QElapsedTimer &clock) {
        // Only copy diagnostic fields. Profiles, readings, paths and command contents stay out.
        return QJsonObject{{"enabled", moduleEnabled(key)},
                           {"connected", data["connected"].toBool()},
                           {"status", data["status"]},
                           {"worker busy", busy},
                           {"last sample age (s)", lastSample(clock)}};
    };
    QJsonObject modules{
        {"custom", QJsonObject{{"enabled", moduleEnabled("custom")},
                              {"definitions", customSources->definitions().size()},
                              {"Home Assistant control", customSources->controlEnabled()},
                              {"cloud allowed", customSources->cloudEnabled()}}},
        {"windows", module("windows", windows, windowsJob.isRunning(), windowsClock)},
        {"hwinfo", QJsonObject{{"enabled", hwinfoEnabled},
                               {"connected", hwinfoReady},
                               {"status", status},
                               {"worker busy", hwinfoJob.isRunning()},
                               {"last sample age (s)", ageSeconds}}},
        {"obs", module("obs", currentObsData(), false, obsClock)},
        {"network", module("network",
                           networkClock.isValid() && !networkSampleFresh()
                               ? QJsonObject{{"connected", false}, {"status", "Network readings have stopped updating."}}
                               : networkData,
                           networkJob.isRunning(), networkClock)},
        {"coretemp", module("coretemp", readerState(coretempData, moduleEnabled("coretemp"), coretempHealthy()),
                             coretempJob.isRunning(), coretempClock)},
        {"flux", QJsonObject{{"enabled", moduleEnabled("flux")}, {"listening", fluxReceiver.isListening()},
                             {"connected", fluxConnected()}, {"status", fluxStatus()},
                             {"port", fluxPort()}, {"expect minute updates", fluxHeartbeat()},
                             {"extended controls enabled", fluxExtended()}, {"controls available", fluxControlsAvailable()},
                             {"controls status", fluxControlsStatus()},
                             {"last sample age (s)", lastSample(fluxClock)}}},
        {"voicemeeter", module("voicemeeter", readerState(voicemeeterData, moduleEnabled("voicemeeter"), voicemeeterHealthy()),
                               voicemeeterJob && voicemeeterJob->isRunning(), voicemeeterClock)},
        {"nvidia", module("nvidia", readerState(nvidiaData, moduleEnabled("nvidia"), nvidiaHealthy()),
                          nvidiaJob.isRunning(), nvidiaClock)},
        {"icue", module("icue", readerState(icueData, icueDirectEnabled(), icueDirectHealthy()),
                        icueJob.isRunning(), icueClock)},
        {"beacn", QJsonObject{{"enabled", moduleEnabled("beacn")},
                              {"connected", beacnData.value("connected").toBool()},
                              {"ready", beacnData.value("ready").toBool()},
                              {"status", beacnData.value("status").toString()},
                              {"worker busy", beacnModule.busy()},
                              {"Home Assistant control", settings.value("modules/beacn/control", false).toBool()},
                              {"cloud control", settings.value("modules/beacn/cloud", false).toBool()}}},
        {"wallpaper",
         QJsonObject{
             {"enabled", moduleEnabled("wallpaper")},
             {"running", wallpaperData["running"].toBool()},
             {"installed", wallpaperData["installed"].toBool()},
             {"status", wallpaperData["status"]},
             {"worker busy", wallpaperJob.isRunning()},
             {"Home Assistant control", settings.value("modules/wallpaper/control", false).toBool()},
             {"cloud control", settings.value("modules/wallpaper/cloud", false).toBool()},
             {"share wallpaper path", settings.value("modules/wallpaper/share_path", false).toBool()}}}};
    auto publicFields = [](const QVariantMap &data, std::initializer_list<const char *> keys) {
        QJsonObject result;
        for (const auto *key : keys) {
            const auto field = QJsonValue::fromVariant(data.value(key));
            if (field.isString() || field.isBool() || field.isDouble())
                result[key] = field;
        }
        return result;
    };
    modules["Home Assistant Web"] = publicFields(homeAssistantWeb->diagnostics(),
        {"enabled", "route", "mode", "state", "lastError", "retries", "browserPid", "retryPending", "muted"});
    auto win = modules["windows"].toObject();
    win["collection permissions"] = sourceOptions();
    win["Home Assistant control permissions"] = controlPermissions();
    win["media worker busy"] = mediaJob.isRunning();
    win["media sample age (s)"] = lastSample(mediaClock);
    win["slow collector busy"] = slowJob.isRunning();
    win["slow sample age (s)"] = lastSample(windowsSlowClock);
    win["displays"] = QJsonObject{{"enabled", displaysEnabled()},
                                  {"ddc", ddcEnabled()},
                                  {"ddc ready", ddcReady() && !ddcValues.isEmpty()},
                                  {"ddc control", settings.value("controls/ddc", false).toBool()},
                                  {"ddc cloud", settings.value("modules/windows/ddc_cloud", false).toBool()},
                                  {"status", displayInfo["status"]},
                                  {"worker busy", displayJob.isRunning()},
                                  {"monitors", displayInfo["monitors"].toArray().size()}};
    const auto lightingState = lighting ? lighting->state() : QJsonObject{};
    win["Dynamic Lighting"] =
        QJsonObject{{"enabled", dynamicLightingState().value("enabled").toBool()},
                    {"Home Assistant control", settings.value("controls/dynamic_lighting", false).toBool()},
                    {"cloud control", settings.value("modules/windows/lighting_cloud", false).toBool()},
                    {"status", lightingState["status"]},
                    {"devices", lightingState["devices"].toArray().size()}};
    modules["windows"] = win;
    auto icue = modules["icue"].toObject();
    icue["RGB enabled"] = icueDirectEnabled();
    icue["RGB Home Assistant control"] = settings.value("modules/icue/control", false).toBool();
    icue["devices"] = icueData["devices"].toArray().size();
    icue["Automation"] =
        QJsonObject{{"enabled", icueAutomationEnabled()},
                    {"connected", automation["connected"].toBool()},
                    {"status", automation["status"]},
                    {"Home Assistant control", settings.value("modules/icue/automationControl", false).toBool()},
                    {"worker busy", icueAutomationJob.isRunning()},
                    {"last sample age (s)", lastSample(automationClock)},
                    {"RGB handoff pending", icueRgbHandoff},
                    {"RGB reset pending", icueReset}};
    modules["icue"] = icue;
    QJsonArray destinations;
    for (const auto &value : installations()) {
        const auto row = value.toMap();
        const auto broker = row.value("mqtt").toMap();
        // Do not include endpoints, usernames, paths, tokens or passwords.
        const auto state = publicFields(row.value("state").toMap(),
            {"clients", "connections", "feedback", "scope", "tls", "status", "phase", "retryAt", "attemptAt",
             "connectedSince", "lastCommunication", "activeType", "switching", "switchError",
             "haEnabledEntities", "haEntityLimit"});
        destinations.append(QJsonObject{{"type", row.value("type").toString()},
            {"enabled", row.value("enabled").toBool()}, {"controls", row.value("controls").toBool()},
            {"connected", row.value("connected").toBool()},
            {"state", state},
            {"mqtt_tls", broker.value("tls").toBool()}, {"mqtt_scope", broker.value("scope").toString()}});
    }
    const QJsonObject connections{
        {"installations", destinations}, {"active route", connectionTransport},
        {"active security", connectionTls}, {"WebSocket", serverStatus},
        {"WebSocket listening", server.isListening()}, {"Home Assistant clients", clientCount},
        {"publishing preset", settings.value("publishingPreset").toString()},
        {"normal publishing interval (ms)", settings.value("publishingNormalMs", 1000).toInt()},
        {"fast publishing interval (ms)", settings.value("publishingHighMs", 100).toInt()}};
    const auto policies = publishingPolicies;
    const auto versions = captureDiagnosticVersions();
    return [=]() mutable {
        int cached = 0, available = 0, selectedCount = 0, missing = 0;
        QSet<QString> liveIds;
        for (const auto &value : latest.readings)
            liveIds.insert(value.toObject()["id"].toString());
        for (const auto &row : catalog) {
            if (row.value("source") != "hwinfo")
                continue;
            const auto id = row.value("id").toString();
            ++cached;
            available += hwinfoReady && row.value("available").toBool();
            selectedCount += selected.contains(id);
            missing += !liveIds.contains(id);
        }
        auto when = [](const QDateTime &t) {
            return t.isValid() ? t.toString(Qt::ISODateWithMs) : QString("Never");
        };
        QString workerDetails;
        for (auto it = workerErrors.cbegin(); it != workerErrors.cend(); ++it)
            workerDetails += "\n" + it.key() + ": " + it.value();
        workerDetails += "\nStorage last successful scan: " +
                         (inventoryAge >= 0 ? QString::number(inventoryAge) + " s ago" : "Never / failed") +
                         (inventoryBusy ? " (scan running)" : "");
        QMap<QString, QJsonObject> counts;
        for (auto it = catalog.cbegin(); it != catalog.cend(); ++it) {
            const auto &row = it.value();
            auto &count = counts[row.value("source").toString()];
            auto increment = [&](const char *key) { count[key] = count[key].toInt() + 1; };
            increment("cached readings");
            if (!selected.contains(it.key()))
                continue;
            increment("selected readings");
            const auto policy = policies[it.key()].toObject();
            const int scope = policy.value("scope").toInt(1);
            if (scope & 1)
                increment("local sharing selected");
            if (scope & 2)
                increment("cloud sharing selected");
            if (policy["high"].toBool())
                increment("fast updates selected");
        }
        auto nvidia = modules["nvidia"].toObject();
        nvidia["errors"] = nvidiaData["errors"];
        QJsonArray gpuDiagnostics;
        for (const auto &value : nvidiaData["devices"].toArray()) {
            const auto gpu = value.toObject();
            gpuDiagnostics.append(QJsonObject{{"name", gpu["name"].toString()},
                                              {"readings", gpu["readings"].toInt()},
                                              {"errors", gpu["errors"].toArray()},
                                              {"unsupported", gpu["unsupported"].toArray()}});
        }
        nvidia["devices"] = gpuDiagnostics;
        modules["nvidia"] = nvidia;
        QString moduleDetails = "\n\nCONNECTIONS\n" +
                                QString::fromUtf8(QJsonDocument(connections).toJson(QJsonDocument::Indented));
        moduleDetails += "Sharing counts are saved selections, including unavailable readings. "
                         "Disabled modules do not publish. Modules use the common transport above.\n";
        const QMap<QString, QString> names{{"windows", "Windows"},
                                           {"hwinfo", "HWiNFO"},
                                           {"what", "WHAT"}, {"obs", "OBS Studio"}, {"network", "PC connectivity"}, {"coretemp", "Core Temp"},
                                           {"flux", "f.lux"},
                                           {"nvidia", "NVIDIA NVML"},
                                           {"icue", "iCUE RGB and Automation"},
                                           {"beacn", "BEACN"},
                                           {"voicemeeter", "Voicemeeter"},
                                           {"wallpaper", "Wallpaper Engine"}};
        for (auto it = modules.begin(); it != modules.end(); ++it) {
            auto state = it.value().toObject();
            auto count = counts.value(it.key());
            for (auto key : {"cached readings", "selected readings", "local sharing selected",
                             "cloud sharing selected", "fast updates selected"})
                state[key] = count[key].toInt();
            moduleDetails += "\n" + names.value(it.key()) + "\n" +
                             QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Indented));
        }
        QString versionDetails;
        if (includeVersions)
            versionDetails = "\nSOFTWARE VERSIONS (installation scan cached for up to 60 seconds)\n" +
                             QString::fromUtf8(QJsonDocument(versions()).toJson(QJsonDocument::Indented));
        return QString("WHAT %1 | Qt %2 | Windows %3\n")
                   .arg(QCoreApplication::applicationVersion(), qVersion(), QSysInfo::kernelVersion()) +
               versionDetails + moduleDetails + "\nHWiNFO READ DETAILS\n" +
               QString(
                   "WHAT %1 | PID %2\nExecutable: %3\nProfile: %4\nHWiNFO source: %5 | Availability gate: "
                   "%6\nLast read attempt: %7\nLast successful parse: %8\nRead result: %9\n%10\nHWiNFO "
                   "timestamp: %11 | Age: %12 s | Poll interval: %13 ms\nLive readings: %14 | Saved: %15 | "
                   "Available: %16 | Selected: %17 | Saved IDs absent from last read: %18\nWindows "
                   "collector: %19\nWebSocket: %20")
                   .arg(QCoreApplication::applicationVersion())
                   .arg(QCoreApplication::applicationPid())
                   .arg(QCoreApplication::applicationFilePath(), directory)
                   .arg(hwinfoEnabled ? "Enabled" : "Disabled", status, when(lastHwinfoAttempt),
                        when(lastHwinfoSuccess), latest.status, latest.details)
                   .arg(latest.pollTime)
                   .arg(ageSeconds)
                   .arg(latest.pollPeriod)
                   .arg(latest.readings.size())
                   .arg(cached)
                   .arg(available)
                   .arg(selectedCount)
                   .arg(missing)
                   .arg(windows["status"].toString(), serverStatus) +
               "\nWORKERS\n" + workerDetails;
    };
}

void Controller::copyDiagnostics() {
    if (!reportBusy && !reportText.isEmpty())
        QApplication::clipboard()->setText(reportText);
}

QJsonObject Controller::snapshot() const {
    return captureSnapshot()();
}

std::function<QJsonObject()> Controller::captureSnapshot() const {
    auto icueState = readerState(icueData, icueDirectEnabled(), icueDirectHealthy());
    icueState["enabled"] = icueDirectEnabled();
    icueState["control_enabled"] =
        icueDirectEnabled() && settings.value("modules/icue/control", false).toBool();
    icueState["connected"] = icueState.value("connected").toBool();
    const auto buildReadings = captureReadings(&selected);
    const auto selectedIds = selected;
    QSet<QString> enabledSources;
    for (auto source : {"what", "windows", "hwinfo", "nvidia", "obs", "network", "coretemp", "flux", "beacn", "voicemeeter", "custom"})
        if (moduleEnabled(source))
            enabledSources.insert(source);
    const bool direct = icueDirectEnabled(), automation = icueAutomationEnabled();
    QJsonObject header{
        {"_publishing", publishingPolicies},
        {"_default_scope", 1},
        {"_delivery_preset", settings.value("publishingPreset").toString()},
        {"_normal_ms", settings.value("publishingNormalMs", 1000).toInt()},
        {"_fast_ms", settings.value("publishingHighMs", 100).toInt()},
        {"type", "snapshot"},
        {"protocol", 2},
        {"device_id", deviceId},
        {"healthy", healthy()},
        {"hwinfo_enabled", settings.value("sources/hwinfo", true).toBool()},
        {"windows_healthy", moduleEnabled("windows") && windowsClock.isValid() &&
                                windowsClock.elapsed() < qMax(30000, sampleTimer.interval() * 3)},
        {"status", sourceStatus()},
        {"sample_time", double(QDateTime::currentSecsSinceEpoch())},
        {"sample_age", double(age())},
        {"publish_seconds", publishTimer.interval() / 1000},
        {"license", settings.value("license", "unknown").toString()},
        {"app", appState()},
        {"entity_cleanup", entityCleanupRequest},
        {"_cleanup_installation", entityCleanupInstallation},
        {"_cleanup_session", entityCleanupSession},

        {"wallpaper", wallpaperShared()},
        {"custom", customSources->shared(true)},
        {"announcements", announcements->state()},
        {"notifications", richNotifications->state()},
        {"beacn", beacnShared()},
        {"voicemeeter", voicemeeterShared()},
        {"dynamic_lighting", lightingShared()},
        {"displays", displaysState(true)},
        {"controls", controlState()},
        {"icue", icueState},
        {"icue_automation", icueAutomationState()}};
    if (fluxExtended())
        header.insert("flux", fluxShared());
    return [=] {
        QJsonArray readings;
        for (const auto &r : buildReadings()) {
            const auto row = r.toObject();
            if (row["source"] == "icue" ? (row["icueAutomation"].toBool() ? automation : direct)
                                        : enabledSources.contains(row["source"].toString()))
                readings.append(r);
        }
        auto frame = header;
        frame["sensors"] = readings;
        if (selectedIds.size() <= PublishingPolicy::maximumWireReadings) {
            frame["selected_sensor_ids"] =
                QJsonArray::fromStringList(QStringList(selectedIds.begin(), selectedIds.end()));
        } else {
            // Cleanup must never interpret a partial selection as permission to remove entities.
            frame.remove("entity_cleanup");
        }
        return frame;
    };
}

void Controller::publish() {
    if (!server.isListening()) {
        emit changed();
        return;
    }
    server.setInterval(publishTimer.interval());
    snapshotPending = true;
    if (!snapshotTimer.isActive())
        snapshotTimer.start();
    emit changed();
}

int Controller::eventSharingScope(const QJsonArray &ids, bool includeControls) const {
    if (ids.isEmpty() || ids.contains("app_display_on"))
        return 3; // Generic events and display metadata apply to both transports.
    int scopes = 0;
    for (const auto &value : ids) {
        const auto id = value.toString();
        if (!selected.contains(id)) {
            // The media control panel can carry volume and mute separately
            // from sensor selection. Its values still respect per-ID scope.
            if (!includeControls || (id != "win_audio_volume" && id != "win_audio_muted") ||
                !controlPermissions()["media"].toBool())
                continue;
        }
        scopes |= publishingPolicies.value(id).toObject().value("scope").toInt(1);
    }
    return scopes;
}

void Controller::publishEvent(QJsonArray ids) {
    if (!server.isListening())
        return;
    const int scopes = eventSharingScope(ids);
    if (!scopes)
        return;
    if (snapshotTasks.size() >= 64) {
        log("Snapshot event backlog exceeded; replacing it with current state");
        publishPolicy();
    }
    const auto build = captureSnapshot();
    const int readingScopes = eventSharingScope(ids, false);
    snapshotTasks.enqueue({[build, ids, scopes, readingScopes] {
                               auto frame = build();
                               frame["_event_ids"] = ids;
                               frame["_event_scopes"] = scopes;
                               frame["_reading_event_scopes"] = readingScopes;
                               return frame;
                           },
                           true, false, snapshotEpoch});
    dispatchSnapshot();
}

void Controller::dispatchSnapshot() {
    if (!server.isListening() || snapshotJob.isRunning())
        return;
    if (snapshotTasks.isEmpty()) {
        if (!snapshotPending)
            return;
        snapshotPending = false;
        snapshotTasks.enqueue({captureSnapshot(), false, false, snapshotEpoch});
    }
    const auto task = snapshotTasks.dequeue();
    snapshotJob.submit(task.build, [this, task](QJsonObject frame) {
        // Permission/selection changes invalidate older in-flight captures.
        if (task.epoch == snapshotEpoch && server.isListening()) {
            if (task.reset)
                server.replaceSnapshot(frame);
            else if (task.event)
                server.setEventSnapshot(frame);
            else
                server.setSnapshot(frame);
        }
        if (!snapshotTasks.isEmpty() || snapshotPending)
            snapshotTimer.start();
    });
}

void Controller::refreshPublishingPolicies() {
    publishingPolicies = {};
    for (const auto &key : settings.allKeys())
        if (key.startsWith("publishing/")) {
            auto policy = QJsonObject::fromVariantMap(settings.value(key).toMap());
            if (!policy.contains("scope"))
                policy["scope"] = 1;
            publishingPolicies[key.mid(11)] = policy;
        }
}

void Controller::publishPolicy() {
    ++snapshotEpoch;
    snapshotTasks.clear();
    snapshotPending = false;
    if (!server.isListening()) {
        emit changed();
        return;
    }
    // Invalidate the network policy immediately; do not leak stale queued data.
    server.replaceSnapshot({});
    snapshotTasks.enqueue({captureSnapshot(), false, true, snapshotEpoch});
    dispatchSnapshot();
    emit changed();
}

void Controller::addSensorToTray(const QString &id) {
    const QSet<QString> wanted{id};
    QVariantList rows;
    for (auto value : allReadings(&wanted)) {
        auto row = value.toObject();
        if (readingBrowserEnabled(row))
            rows << row.toVariantMap();
    }
    sensorTray->setReadings(rows, false);
    sensorTray->add(id);
}

namespace {
const QVariantMap defaultUiTimings{
    {"hover", 140},
    {"controls", 120},
    {"panels", 250},
    {"lists", 170},
    {"pages", 320},
    {"dialogEnter", 250},
    {"dialogExit", 180},
    {"logo", 1500},
    {"logoPause", 180},
    {"toast", 3500}
};

int boundedUiTiming(const QString &key, int value) {
    const int minimum = key == "logo" ? 250 : key == "toast" ? 500 : 0;
    const int maximum = key == "logo"        ? 10000
                        : key == "logoPause" ? 5000
                        : key == "toast"     ? 30000
                                             : 2000;
    return qBound(minimum, value, maximum);
}
} // namespace

QString Controller::windowMode() const {
    const auto mode = settings.value("ui/window_mode", "normal").toString();
    return mode == "maximised" || mode == "fullscreen" ? mode : QString("normal");
}

void Controller::setWindowMode(const QString &mode) {
    if ((mode != "normal" && mode != "maximised" && mode != "fullscreen") || mode == windowMode())
        return;
    settings.setValue("ui/window_mode", mode);
    scheduleSettingsFlush();
}

QVariantMap Controller::uiTimings() const {
    auto values = defaultUiTimings;
    for (auto it = values.begin(); it != values.end(); ++it) {
        bool valid = false;
        const int stored = settings.value("ui/timing/" + it.key(), it.value()).toInt(&valid);
        it.value() = boundedUiTiming(it.key(), valid ? stored : it.value().toInt());
    }
    return values;
}

void Controller::setUiTiming(const QString &key, int milliseconds) {
    if (!defaultUiTimings.contains(key))
        return;
    settings.setValue("ui/timing/" + key, boundedUiTiming(key, milliseconds));
    scheduleSettingsFlush();
    emit changed();
}

void Controller::resetUiTimings() {
    settings.remove("ui/timing");
    scheduleSettingsFlush();
    emit changed();
}
