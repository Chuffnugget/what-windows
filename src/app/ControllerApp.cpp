#include "Controller.h"
#include "AppRuntime.h"
#include "Architecture.h"
#include "InstallationConfig.h"
#include <QCoreApplication>
#include <QApplication>
#include <QPalette>
#include <QClipboard>
#include <cmath>

void Controller::requestHaEntity(const QVariantMap &row) {
    const auto id = row.value("id").toString();
    QStringList keys;
    // The integration accepts up to 16 registry keys, each at most 512 characters.
    constexpr int maxKeyLength = 512;
    if (!id.isEmpty() && id.size() <= maxKeyLength) {
        keys.append(id);
        if (id == "app_logging_enabled")
            keys.append("app_logging");
        if (id == "app_normal_interval")
            keys.append("app_publish_interval");
        if (row.value("control") == "beacn")
            keys.append("beacn_" + row.value("beacn").toMap().value("id").toString());
        if (id.startsWith("icue_auto_"))
            keys.append("icue_automation_" + id.mid(10));
        if (id.startsWith("icue_lighting_control_")) {
            const auto parameter = id.mid(QStringLiteral("icue_lighting_control_").size());
            // Colour 1 belongs to the effect light. Colour 2 is a separate light.
            const auto suffix = parameter == "Color1" ? QStringLiteral("effect")
                              : parameter == "Color2" ? QStringLiteral("colour_2")
                                                      : parameter.toLower();
            keys.append("icue_lighting_" + suffix);
            if (parameter == "effect")
                keys.append("icue_lighting_stop");
        }
        if (row.contains("icueProperty")) {
            const auto prefix = id.left(id.lastIndexOf('_') + 1);
            const auto property = row.value("icueProperty").toInt();
            keys.append(prefix + (property == 5 ? "equalizer" : "control_" + QString::number(property)));
        }
        const auto monitor = row.value("monitor").toString();
        const auto prefix = "windows_displays_" + monitor + "_";
        if (row.value("control") == "display") {
            for (const auto *suffix : {"arrangement", "layout", "keep", "revert"})
                keys.append("windows_displays_" + QString::fromLatin1(suffix));
            if (!monitor.isEmpty())
                keys << prefix + "mode" << prefix + "primary";
        }
        if (row.value("control") == "ddc" && !monitor.isEmpty()) {
            for (const auto *feature : {"brightness", "contrast", "input"})
                keys.append(prefix + feature);
        }
        if (id.startsWith("win_display_") && (row.value("ddc").toBool() || id.endsWith("_mode") ||
                                               id.endsWith("_primary")))
            keys.append("windows_displays_" + id.mid(QStringLiteral("win_display_").size()));
        if (id.startsWith("voicemeeter_") && (id.endsWith("_gain") || id.endsWith("_mute")))
            keys.append("voicemeeter_control_" + id.mid(QStringLiteral("voicemeeter_").size()));
        if (row.value("control") == "wallpaper") {
            for (const auto *suffix : {"status", "current", "pause", "play", "stop", "mute", "unmute",
                                       "nextWallpaper", "hideIcons", "showIcons"})
                keys.append("wallpaper_engine_" + QString::fromLatin1(suffix));
        }
        keys.removeIf([](const QString &key) { return key.size() > maxKeyLength; });
    }
    haEntityLookup = {{"reading", id}, {"entities", QStringList{}},
        {"message", haFeedbackAvailable ? "Looking up the Home Assistant entity ID…"
            : "Connect Home Assistant with the updated WHAT integration to look up entity IDs."}};
    emit haEntityChanged();
    server.setEntityLookup(id, keys);
}

bool Controller::copyTextToClipboard(const QString &text) {
    auto *clipboard = QApplication::clipboard();
    clipboard->setText(text);
    return clipboard->text() == text;
}

bool Controller::copyHaEntity(const QString &entity) {
    if (!haEntityLookup.value("entities").toStringList().contains(entity))
        return false;
    return copyTextToClipboard(entity);
}

QString Controller::uiTheme() const {
    const auto name = settings.value("ui/theme", "blue").toString();
    return QStringList{"blue", "dark-grey", "slate", "forest", "plum"}.contains(name) ? name : "blue";
}

int Controller::sidebarWidth() const {
    return qBound(180, settings.value("ui/sidebar_width", 204).toInt(), 360);
}

bool Controller::sidebarCollapsed() const {
    return settings.value("ui/sidebar_collapsed", false).toBool();
}

void Controller::setSidebarLayout(int width, bool collapsed) {
    width = qBound(180, width, 360);
    if (width == sidebarWidth() && collapsed == sidebarCollapsed())
        return;
    settings.setValue("ui/sidebar_width", width);
    settings.setValue("ui/sidebar_collapsed", collapsed);
    scheduleSettingsFlush();
    emit sidebarChanged();
}

void Controller::setUiTheme(const QString &name) {
    if (!QStringList{"blue", "dark-grey", "slate", "forest", "plum"}.contains(name) || name == uiTheme())
        return;
    settings.setValue("ui/theme", name);
    scheduleSettingsFlush();
    emit uiThemeChanged();
}

namespace {
QStringList normaliseModuleOrder(const QStringList &saved) {
    const QStringList defaults{"beacn", "wallpaper", "icue", "nvidia", "coretemp",
                               "hwinfo", "custom", "windows", "haweb", "desktop", "voicemeeter", "flux", "obs", "network"};
    QStringList order;
    for (const auto &key : saved)
        if (defaults.contains(key) && !order.contains(key))
            order.append(key);
    // New modules appear at the end without disturbing the user's existing order.
    for (const auto &key : defaults)
        if (!order.contains(key))
            order.append(key);
    return order;
}
}

QStringList Controller::moduleOrder() const {
    return normaliseModuleOrder(settings.value("ui/module_order").toStringList());
}

void Controller::initialiseWizard() {
    // Record first launch before automatic IDs and defaults populate a new profile.
    const bool fresh = !settings.contains("device_id") && !settings.contains("connections/installations");
    // The automated loopback harness requires an immediate listener. Interactive
    // first runs must wait for an explicit choice before announcing a new PC.
    if (fresh && (!testMode || isolatedProfile) && !settings.contains("service_enabled"))
        settings.setValue("service_enabled", false);
    if (!settings.contains("wizard/first_run"))
        settings.setValue("wizard/first_run", fresh);
    // Pre-Wizard profiles already knew the original modules. Keep those choices.
    const QStringList original{"beacn","wallpaper","icue","nvidia","coretemp","hwinfo",
                               "custom","windows","haweb","desktop","voicemeeter","flux"};
    const auto reviewed = settings.value("wizard/reviewed", original).toStringList();
    const auto keys = settings.allKeys();
    auto features = moduleOrder();
    features.append("update_restart");
    for (const auto &key : features) {
        if (!Architecture::moduleAvailable(key)) continue;
        wizardFeatures.append(key);
        if (reviewed.contains(key)) continue;
        const auto prefix = "modules/" + key + "/";
        const bool configured = key == "update_restart" ? settings.contains("sources/update_restart")
            : std::any_of(keys.cbegin(), keys.cend(), [&](const QString &k) { return k.startsWith(prefix); });
        if (!configured) newWizardFeatures.append(key);
    }
    firstRunWizard = settings.value("wizard/first_run").toBool();
}

QVariantMap Controller::wizardState() const {
    return {{"firstRun",firstRunWizard},{"available",wizardFeatures},{"pending",newWizardFeatures},
            {"showOnLaunch",firstRunWizard || !newWizardFeatures.isEmpty()}};
}

QVariantMap Controller::wizardReviewInfo() const {
    // Read the latest settings and listener state on each review refresh.
    // The regular UI cache can still predate a save or a transport change.
    auto snapshot = info();
    auto homes = installations();
    InstallationConfig::labelHomes(homes);
    snapshot["homes"] = homes;
    return snapshot;
}

void Controller::finishWizard() {
    auto reviewed = settings.value("wizard/reviewed").toStringList();
    for (const auto &key : wizardFeatures)
        if (!reviewed.contains(key)) reviewed.append(key);
    settings.setValue("wizard/first_run",false);
    settings.setValue("wizard/reviewed",reviewed);
    firstRunWizard = false;
    newWizardFeatures.clear();
    scheduleSettingsFlush();
    emit wizardStateChanged();
}

void Controller::setModuleOrder(const QStringList &requested) {
    const auto order = normaliseModuleOrder(requested);
    if (order == moduleOrder())
        return;
    settings.setValue("ui/module_order", order);
    scheduleSettingsFlush();
    emit moduleOrderChanged();
}

void Controller::applyWidgetTheme(const QVariantMap &colours) {
    // Theme.qml owns the colours. Apply them only when a theme changes, without
    // recreating menus or storing a second palette in the profile.
    const QPair<QPalette::ColorRole, const char *> roles[] = {
        {QPalette::Window, "canvas"}, {QPalette::Base, "field"},
        {QPalette::Button, "button"}, {QPalette::AlternateBase, "hover"},
        {QPalette::Shadow, "pressed"}, {QPalette::Mid, "outline"},
        {QPalette::Dark, "separator"}, {QPalette::Midlight, "muted"},
        {QPalette::WindowText, "ink"}, {QPalette::Text, "ink"},
        {QPalette::ButtonText, "ink"}, {QPalette::ToolTipBase, "surface"},
        {QPalette::ToolTipText, "ink"}, {QPalette::PlaceholderText, "muted"},
        {QPalette::Highlight, "accent"}, {QPalette::HighlightedText, "accentText"},
        {QPalette::Link, "accent"}, {QPalette::LinkVisited, "accentHover"}
    };
    auto palette = QApplication::palette();
    for (const auto &[role, key] : roles) {
        const auto colour = colours.value(key).value<QColor>();
        if (!colour.isValid())
            return;
        palette.setColor(role, colour);
    }
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, palette.color(QPalette::Midlight));
    if (palette == QApplication::palette())
        return;
    QApplication::setPalette(palette);
    // Qt caches palette(...) values in widget stylesheets. Refresh existing
    // tray menus and notices as well as widgets opened after this change.
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (!widget->styleSheet().isEmpty())
            widget->setStyleSheet(widget->styleSheet());
    }
}

// Keep the existing uptime ID visible alongside CPU and memory even when
// Windows collection is off. Optional readings have separate sharing policies.
const QList<Controller::CoreReading> &Controller::coreRegistry() {
    static const QList<CoreReading> readings{
        {"app_cpu", "Process", "WHAT CPU usage", "number", "%", "",
         [](const Controller &c) -> QJsonValue { return c.appMetrics.value("cpu_percent"); }},
        {"app_memory", "Process", "WHAT memory usage", "number", "MiB", "",
         [](const Controller &c) -> QJsonValue { return c.appMetrics["memory_bytes"].isDouble() ? QJsonValue(c.appMetrics["memory_bytes"].toDouble() / 1048576.0) : QJsonValue(QJsonValue::Null); }},
        {"app_uptime", "Process", "WHAT uptime", "number", "s", "",
         [](const Controller &c) -> QJsonValue { return c.appMetrics.value("uptime_seconds"); }},
        {"app_version", "Process", "WHAT version", "text", "", "",
         [](const Controller &) -> QJsonValue { return QCoreApplication::applicationVersion(); }},
        {"app_logging_enabled", "Process", "Diagnostic logging", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.diagnosticLoggingEnabled(); }},
        {"app_normal_interval", "Process", "Normal publishing interval", "number", "ms", "",
         [](const Controller &c) -> QJsonValue { return c.appState().value("publishing_interval_ms"); }},
        {"app_high_interval", "Process", "Fast publishing interval", "number", "ms", "",
         [](const Controller &c) -> QJsonValue { return c.appState().value("high_interval_ms"); }},
        {"app_listening", "Connections", "WHAT API listening", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.serviceListening(); }},
        {"app_transport", "Connections", "Active connection mode", "text", "", "",
         [](const Controller &c) -> QJsonValue { return c.connectionTransport; }},
        {"app_local_connected", "Connections", "LAN connected", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.clientCount > 0 && (c.connectionTransport == "local" || c.connectionTransport == "hybrid"); }},
        {"app_cloud_connected", "Connections", "Cloud connected", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.clientCount > 0 && (c.connectionTransport == "cloud" || c.connectionTransport == "hybrid"); }},
        {"app_tls", "Connections", "Active TLS versions", "text", "", "",
         [](const Controller &c) -> QJsonValue { return c.connectionTls; }},
        {"app_certificate_expiry", "Connections", "Certificate expiry", "timestamp", "", "",
         [](const Controller &c) -> QJsonValue { return c.tlsConfiguration.localCertificate().expiryDate().toUTC().toString(Qt::ISODate); }},
        {"app_desktop_enabled", "Modules", "WHAT Desktop enabled", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.desktop->enabled(); }},
        {"app_desktop_running", "Modules", "WHAT Desktop running", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.desktop->running(); }},
        {"app_haweb_enabled", "Modules", "Home Assistant Web enabled", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.homeAssistantWeb->enabled(); }},
        {"app_haweb_ready", "Modules", "Home Assistant Web ready", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.homeAssistantWeb->enabled() && c.homeAssistantWeb->ready(); }},
        {"app_haweb_overlay", "Modules", "Web overlay visible", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.homeAssistantWeb->overlayVisible(); }},
        {"app_wallpaper_running", "Modules", "Wallpaper Engine running", "binary", "", "wallpaper",
         [](const Controller &c) -> QJsonValue { return c.wallpaperData.value("running"); }},
        {"app_wallpaper_installed", "Modules", "Wallpaper Engine installed", "binary", "", "wallpaper",
         [](const Controller &c) -> QJsonValue { return c.wallpaperData.value("installed"); }},
        {"app_custom_enabled", "Modules", "Custom sources enabled", "binary", "", "",
         [](const Controller &c) -> QJsonValue { return c.moduleEnabled("custom"); }},
        {"app_beacn_connected", "Modules", "BEACN driver connected", "binary", "", "beacn",
         [](const Controller &c) -> QJsonValue {
             return c.beacnData.value("driver_connected", c.beacnData.value("connected")).toBool();
         }},
        {"app_voicemeeter_connected", "Modules", "Voicemeeter connected", "binary", "", "voicemeeter",
         [](const Controller &c) -> QJsonValue { return c.voicemeeterHealthy(); }},
        {"app_icue_connected", "Modules", "iCUE SDK connected", "binary", "", "icue",
         [](const Controller &c) -> QJsonValue { return c.icueDirectHealthy(); }},
        {"app_icue_automation", "Modules", "iCUE Automation connected", "binary", "", "icue",
         [](const Controller &c) -> QJsonValue { return c.icueAutomationState()["connected"].toBool(); }},
        {"app_coretemp_connected", "Modules", "Core Temp connected", "binary", "", "coretemp",
         [](const Controller &c) -> QJsonValue { return c.coretempHealthy(); }},
        {"app_nvidia_connected", "Modules", "NVIDIA connected", "binary", "", "nvidia",
         [](const Controller &c) -> QJsonValue { return c.nvidiaHealthy(); }},
        {"app_flux_connected", "Modules", "f.lux connected", "binary", "", "flux",
         [](const Controller &c) -> QJsonValue { return c.fluxConnected(); }},
        {"app_network_ready", "Modules", "Network status available", "binary", "", "network",
         [](const Controller &c) -> QJsonValue { return c.networkHealthy(); }},
        {"app_displays_ready", "Modules", "Display controls ready", "binary", "", "windows",
         [](const Controller &c) -> QJsonValue { return c.displaysReady(); }},
    };
    return readings;
}

bool Controller::coreReading(const QString &id) {
    if (!id.startsWith("app_")) return false;
    for (const auto &reading : coreRegistry())
        if (reading.id == id) return true;
    return false;
}

void Controller::appendCoreReadings(QJsonArray &rows, const QSet<QString> *ids) const {
    for (const auto &reading : coreRegistry()) {
        if (ids && !ids->contains(reading.id)) continue;
        auto value = reading.module.isEmpty() || moduleEnabled(reading.module)
            ? reading.read(*this) : QJsonValue(QJsonValue::Null);
        if (value.isUndefined() || (value.isString() && value.toString().isEmpty())) value = QJsonValue::Null;
        rows.append(QJsonObject{{"id", reading.id}, {"source","what"}, {"group",reading.group},
                                {"name",reading.name}, {"kind",reading.kind}, {"value",value},
                                {"unit",reading.unit}, {"available",!value.isNull()}, {"type",0},
                                {"recommended",false}, {"state_class",reading.kind == "number" ? "measurement" : ""}});
    }
}

void Controller::startAppMonitoring() {
    appUpdate = {{"installed", WHAT_VERSION},
                 {"latest", QJsonValue::Null},
                 {"release_url", QJsonValue::Null},
                 {"checked_at", QJsonValue::Null},
                 {"channel", settings.value("updates/beta", false).toBool() ? "beta" : "stable"},
                 {"busy", false}};
    auto usage = std::make_shared<AppUsage>();
    auto sample = [this, usage] {
        if (appJob.isRunning() || appRestartPending)
            return;
        appJob.submit([usage] { return usage->sample(); },
                      [this](QJsonObject metrics) {
                          metrics["uptime_seconds"] = double(appClock.elapsed() / 1000);
                          appMetrics = metrics;
                          publish();
                      });
    };
    connect(&appStatusTimer, &QTimer::timeout, this, sample);
    appStatusTimer.start(5000);
    QTimer::singleShot(0, this, sample);
}

QJsonObject Controller::appState() const {
    auto state = appMetrics;
    state["version"] = 1;
    state["control_enabled"] = settings.value("controls/what", false).toBool();
    state["logging"] = settings.value("diagnostics/logging", false).toBool();
    const int normal = qBound(100, settings.value("publishingNormalMs", 1000).toInt(), 60000);
    state["publishing_interval_ms"] = normal;
    state["high_interval_ms"] = qBound(50, settings.value("publishingHighMs", 100).toInt(), normal);
    state["restart_available"] =
        !appRestartPending && bool(restartLauncher) && (!restartBlocked || !restartBlocked());
    state["update"] = appUpdate;
    return state;
}

void Controller::setAppControlEnabled(bool enabled) {
    ++*commandEpoch;
    settings.setValue("controls/what", enabled);
    scheduleSettingsFlush();
    publishPolicy();
}

void Controller::setDiagnosticLogging(bool enabled) {
    if (diagnosticLoggingEnabled() == enabled)
        return;
    settings.setValue("diagnostics/logging", enabled);
    // Enabling logging (including from Home Assistant) never grants memory capture.
    settings.setValue("diagnostics/dumps", false);
    server.setDiagnostics(enabled);
    scheduleSettingsFlush();
    emit diagnosticSettingsChanged();
    flushSettingsAsync();
    publish();
}

void Controller::setAppUpdate(const QJsonObject &update) {
    if (appUpdate == update)
        return;
    appUpdate = update;
    publish();
}

void Controller::handleAppCommand(const QString &session, const QJsonObject &command, QDeadlineTimer startBy) {
    const auto id = command["id"].toString(), action = command["action"].toString();
    const auto args = command["args"].toObject();
    auto reject = [&](const QString &message) { server.replyCommand(session, id, false, message); };
    if (!settings.value("controls/what", false).toBool()) {
        reject("Enable Allow Home Assistant to Manage WHAT in the app's Pairing and Security settings");
        return;
    }
    auto lease = server.commandLease(session);
    if (!lease || !lease->load())
        return;
    if (appRestartPending) {
        reject("WHAT is already preparing to restart");
        return;
    }
    if (action == "app_logging") {
        if (args.size() != 1 || !args["value"].isBool()) {
            reject("Logging requires a boolean value");
            return;
        }
        setDiagnosticLogging(args["value"].toBool());
        if (diagnosticLoggingEnabled() != args["value"].toBool() || !diagnosticPolicyError.isEmpty()) {
            reject("WHAT could not apply the logging setting. Check Diagnostics on the PC.");
            return;
        }
    } else if (action == "app_publish_interval") {
        const double value = args["value"].toDouble(-1);
        const int high = appState()["high_interval_ms"].toInt();
        if (args.size() != 1 || !args["value"].isDouble() || !std::isfinite(value) ||
            std::floor(value) != value || value < qMax(100, high) || value > 60000) {
            reject(
                "Publishing interval must be a whole number from the high-priority interval to 60000 ms (minimum 100 ms)");
            return;
        }
        setPublishingIntervals(int(value), high);
    } else if (action == "app_restart") {
        if (!args.isEmpty() || !appState()["restart_available"].toBool() || appJob.isRunning()) {
            reject("WHAT cannot restart while another app operation is running");
            return;
        }
        if (!desktop->prepareForExit()) {
            reject("WHAT cannot restart because the Desktop layout could not be saved");
            return;
        }
        if (testMode) {
            server.replyCommand(session, id, true, "Restart accepted (test mode; no process was restarted)");
            return;
        }
        appRestartPending = true;
        const auto generation = commandEpoch->load();
        const auto launch = restartLauncher;
        const auto handoff = std::make_shared<AppRestart::Handoff>();
        // Launch off the GUI thread. The replacement waits for this process to exit,
        // so settings, the profile lock and worker shutdown finish before it starts.
        appJob.onStatus = [this, session, id](const QString &error) {
            if (!error.isEmpty()) {
                appRestartPending = false;
                server.replyCommand(session, id, false, error);
            }
        };
        auto launchIfCurrent = [launch, handoff, lease, epoch = commandEpoch, generation, startBy] {
            if (startBy.hasExpired() || !lease->load() || epoch->load() != generation)
                return QString("Restart cancelled before launch");
            return launch(*handoff);
        };
        const auto restartCurrent = [this, lease, generation, deadline = QDeadlineTimer(AppRestart::handoffTimeoutMs)] {
            return lease->load() && commandEpoch->load() == generation && !deadline.hasExpired();
        };
        appJob.submit(launchIfCurrent, [this, session, id, restartCurrent, handoff](const QString &error) {
            appJob.onStatus = {};
            if (!error.isEmpty() || !restartCurrent()) {
                appRestartPending = false;
                server.replyCommand(session, id, false, error.isEmpty() ? "Restart cancelled" : error);
                return;
            }
            server.replyCommand(session, id, true, "Restart accepted. WHAT will restart after the final save.");
            // Allow the network worker to send the acknowledgement before shutdown.
            QTimer::singleShot(250, this, [this, restartCurrent, handoff] {
                // The client may disconnect or the replacement may time out
                // while the final Desktop changes are being written.
                if (restartCurrent() && (!restartBlocked || !restartBlocked()) &&
                    desktop->prepareForExit() && restartCurrent() && handoff->approve())
                    // An approved restart must not be vetoed by taskbar-icon windows.
                    QCoreApplication::exit(0);
                else
                    appRestartPending = false;
            });
        });
        return;
    } else {
        reject("Unknown WHAT app command");
        return;
    }
    server.replyCommand(session, id, true, "Setting applied");
}
