// Read-only by default. --roundtrip opts into small volume/brightness changes
// followed by restoration; --volume-roundtrip limits this to the Game fader.
// --volume-check sends its unchanged value; --samples repeats these timing checks.
// --inspect checks a file without opening the driver.
#include "modules/beacn/BeacnModule.h"
#include "modules/beacn/InstalledFiles.h"
#include "modules/beacn/BeacnAudio.h"
#include <QCoreApplication>
#include <QTimer>
#include <QJsonDocument>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonArray>
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName("WHAT");
    app.setApplicationName("WHAT BEACN probe");
    const auto arguments = app.arguments();
    const auto output = arguments.value(1).startsWith("--") ? QString{} : arguments.value(1);
    const auto save = [&](const QVariantMap &state, int result) {
        const auto bytes = QJsonDocument::fromVariant(state).toJson();
        if (output.isEmpty()) {
            QFile stream;
            if (stream.open(stdout, QIODevice::WriteOnly) && stream.write(bytes) == bytes.size() && stream.flush())
                return result;
        } else {
            QSaveFile file(output);
            if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
                return result;
        }
        qWarning("Could not write the BEACN probe report.");
        return 5;
    };
    const int inspect = arguments.indexOf("--inspect");
    if (inspect >= 0) {
        const auto exe = arguments.value(inspect + 1);
        const auto driver = arguments.value(inspect + 2);
        if (exe.isEmpty() || exe.startsWith("--") || driver.startsWith("--") ||
            (!output.isEmpty() && (QFileInfo(output) == QFileInfo(exe) ||
                                   (!driver.isEmpty() && QFileInfo(output) == QFileInfo(driver)))))
            return 1;
        const auto state = discoverInstalledFiles(exe, driver, false);
        const bool supported = (state.value("appValid").toBool() || state.value("audioMode").toBool())
            && (driver.isEmpty() || state.value("driverValid").toBool());
        return save(state, supported ? 0 : 2);
    }
    if (arguments.contains("--audio-check")) {
        QVariantMap state;
        const auto profile = BeacnAudio::currentProfile();
        const auto endpoints = BeacnAudio::endpoints();
        const auto defaults = BeacnAudio::windowsDefaults();
        BeacnAudio::addToSnapshot(state, endpoints, profile, defaults);
        QStringList names;
        for (const auto &entry : endpoints)
            names << entry.toMap().value("name").toString();
        return save({{"status", state.value("status")}, {"endpoints", names},
                     {"controls", state.value("controls").toList().size()},
                     {"profileChannels", profile.value("channels").toList().size()},
                     {"observedDefaults", defaults.size() - defaults.count(QString())},
                     {"listeningDevice", profile.contains("listeningA")}},
                    state.value("ready").toBool() ? 0 : 2);
    }
    BeacnModule module;
    int ticks = 0;
    qint64 maxMainThreadGap = 0;
    QElapsedTimer heartbeatClock;
    heartbeatClock.start();
    QTimer heartbeat;
    heartbeat.setInterval(20);
    QObject::connect(&heartbeat, &QTimer::timeout, &app, [&] {
        ++ticks;
        maxMainThreadGap = qMax(maxMainThreadGap, heartbeatClock.restart());
    });
    heartbeat.start();
    const bool volumeCheck = arguments.contains("--volume-check");
    const bool volumeRoundtrip = arguments.contains("--volume-roundtrip");
    const bool volumeOnly = volumeCheck || volumeRoundtrip;
    const bool roundtrip = volumeOnly || arguments.contains("--roundtrip");
    const int samplesAt = arguments.indexOf("--samples");
    const int samples = samplesAt >= 0 && samplesAt + 1 < arguments.size()
                            ? qBound(1, arguments[samplesAt + 1].toInt(), 20) : 1;
    int discoverySnapshots = 0;
    QVariantMap latest;
    QList<QJsonObject> commands;
    QJsonArray results;
    auto epoch = std::make_shared<std::atomic_uint64_t>(0);
    bool started = false;
    bool success = true;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(60000);
    std::function<void()> next;
    next = [&] {
        if (commands.isEmpty()) {
            latest["roundtrip"] = results.toVariantList();
            latest["roundtrip_passed"] = success;
            app.exit(save(latest, success ? 0 : 4));
            return;
        }
        // Each command has its own deadline. A long series of samples must
        // never use up the time needed to restore the original value.
        timeout.start();
        const auto command = commands.takeFirst();
        QElapsedTimer latency;
        latency.start();
        module.command(command, {}, epoch, 0, [&, command, latency](bool ok, const QString &message) {
            const auto commandMs = latency.elapsed();
            // Wait for the vendor's queued UI/model updates before readback.
            QTimer::singleShot(1400, &app, [&, command, ok, message, commandMs] {
                QJsonValue observed;
                for (const auto &item : latest["controls"].toList()) {
                    const auto control = item.toMap();
                    if (control["id"].toString() == command["control"].toString())
                        observed = QJsonValue::fromVariant(control["value"]);
                }
                const auto expected = command["value"];
                const bool matched = expected.isDouble() && observed.isDouble()
                                         ? qAbs(expected.toDouble() - observed.toDouble()) < 0.01
                                         : expected == observed;
                success &= ok && matched;
                results.append(QJsonObject{{"command", command},
                                           {"accepted", ok},
                                           {"matched", matched},
                                           {"observed", observed},
                                           {"message", message}, {"command_ms", commandMs},
                                           {"main_thread_max_gap_ms", maxMainThreadGap}});
                // The following step restores the original value even if the
                // readback failed. The module still blocks uncertain dispatches.
                next();
            });
        });
    };
    QObject::connect(&module, &BeacnModule::snapshot, &app, [&](QVariantMap state) {
        if (state.value("discovering").toBool())
            ++discoverySnapshots;
        state["discovery_snapshots"] = discoverySnapshots;
        state["main_thread_heartbeats"] = ticks;
        latest = state;
        if (started || !state.value("ready").toBool())
            return; // Initial native discovery runs independently of the command worker.
        started = true;
        if (!roundtrip) {
            app.exit(save(state, 0));
            return;
        }
        for (const auto &item : state["controls"].toList()) {
            const auto control = item.toMap();
            const auto id = control["id"].toString();
            if (!control["available"].toBool() || (volumeOnly && id != "volume_2"))
                continue;
            if (id == "volume_2" || id == "screen_brightness" || id == "button_brightness") {
                const double original = control["value"].toDouble();
                const double target = volumeCheck ? original
                    : id == "volume_2" ? qMax(0.0, original - 0.25)
                    : original < control["max"].toDouble() ? original + 1 : original - 1;
                for (int n = 0; n < (volumeOnly ? samples : 1); ++n) {
                    commands.append(QJsonObject{{"control", id}, {"value", target}});
                    if (!volumeCheck)
                        commands.append(QJsonObject{{"control", id}, {"value", original}});
                }
            }
        }
        success = commands.size() == (volumeOnly ? samples * (volumeCheck ? 1 : 2) : 6);
        if (!success)
            commands.clear(); // Do not change a subset when the full check is unavailable.
        QTimer::singleShot(0, &app, next);
    });
    QObject::connect(&timeout, &QTimer::timeout, &app, [&] {
        app.exit(save(latest, 3));
    });
    timeout.start();
    module.configure(true, {}, {});
    return app.exec();
}
