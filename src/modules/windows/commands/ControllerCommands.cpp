#include "app/Controller.h"
#include "modules/windows/commands/WindowsCommands.h"
#include "modules/windows/commands/ShellCommand.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QUuid>
#include <QRegularExpression>

namespace {
// win_media_album_art matches the win_media_ prefix but is metadata, not a
// control: mirroring its Base64 value into controls.values would exceed the
// 512-character control-value limit and invalidate the entire controls frame.
bool isMediaControlId(const QString &id) {
    return id != "win_media_album_art" &&
           (id.startsWith("win_media_") || id == "win_audio_volume" || id == "win_audio_muted");
}
} // namespace

QJsonObject Controller::controlPermissions() const {
    QJsonObject result;
    for (const auto &key :
         {"media", "power", "power_plan", "urls", "monitor", "shell", "notifications", "input", "announcements"})
        result[key] = moduleEnabled("windows") && settings.value(QString("controls/") + key, false).toBool();
    if (!sourceOptions()["media"].toBool())
        result["media"] = false;
    return result;
}

void Controller::setControlPermission(const QString &permission, bool enabled) {
    if (!controlPermissions().contains(permission))
        return;
    ++*commandEpoch;
    settings.setValue("controls/" + permission, enabled);
    if (permission == "power_plan")
        invalidatePowerState();
    if (announcements)
        announcements->setPermitted(controlPermissions()["announcements"].toBool());
    if (richNotifications)
        richNotifications->setPermitted(controlPermissions()["notifications"].toBool());
    if (permission == "media" && enabled) {
        settings.setValue("sources/media", true);
        ++collectionGeneration;
        refreshWindowsJobs();
    }
    scheduleSettingsFlush();
    log(QString("Remote %1 commands %2").arg(permission, enabled ? "enabled" : "disabled"));
    sampleWindows();
    publishPolicy();
    emit sensorsChanged();
}

QJsonObject Controller::controlState() const {
    auto permissions = controlPermissions();
    const bool shell = permissions.take("shell").toBool();
    const bool notifications = permissions.take("notifications").toBool();
    const bool input = permissions.take("input").toBool();
    permissions.remove("announcements");
    QJsonObject values;
    QSet<QString> mediaIds;
    if (permissions["media"].toBool())
        for (auto it = catalog.cbegin(); it != catalog.cend(); ++it)
            if (isMediaControlId(it.key()))
                mediaIds.insert(it.key());
    if (permissions["media"].toBool())
        for (const auto &entry : allReadings(&mediaIds)) {
            const auto row = entry.toObject();
            const auto id = row["id"].toString();
            if (row["available"].toBool() && isMediaControlId(id))
                values[id] = row["value"];
        }
    return {{"version", 1},
            {"permissions", permissions},
            {"shell_enabled", shell},
            {"notifications_enabled", notifications},
            {"input_enabled", input},
            {"values", values},
            {"power", permissions["power_plan"].toBool() && !powerFreshUntil.hasExpired() ? powerInfo : QJsonObject{}}};
}

void Controller::handleCommand(const QString &session, const QJsonObject &command, QDeadlineTimer startBy) {
    if (startBy.hasExpired()) {
        server.replyCommand(session, command["id"].toString(), false, "Command deadline expired before dispatch");
        return;
    }
    if (command.contains("_policy_generation") &&
        quint64(command["_policy_generation"].toDouble()) != server.policyGeneration()) {
        server.replyCommand(session, command["id"].toString(), false,
                            "Command cancelled: sharing policy changed");
        return;
    }
    if (command["action"].toString().startsWith("app_")) {
        handleAppCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "entity_cleanup_result") {
        handleEntityCleanupResult(session, command);
        return;
    }
    if (command["action"] == "dynamic_lighting") {
        handleDynamicLightingCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "voicemeeter") {
        handleVoicemeeterCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "flux") {
        handleFluxCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "beacn") {
        handleBeacnCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "wallpaper") {
        handleWallpaperCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "notify") {
        handleNotificationCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "display") {
        handleDisplayCommand(session, command, startBy);
        return;
    }
    if (command["action"] == "custom_action") {
        handleCustomAction(session, command, startBy);
        return;
    }
    if (QStringList{"speak", "play_audio", "audio_control"}.contains(command["action"].toString())) {
        handleAnnouncementCommand(session, command, startBy);
        return;
    }
    if (command["action"].toString().startsWith("icue_")) {
        handleIcueCommand(session, command, startBy);
        return;
    }
    const auto id = command["id"].toString(), action = command["action"].toString();
    const auto args = command["args"].toObject();
    appendCommandStream(QString("\n[%1] Home Assistant → %2 %3\n")
                            .arg(QDateTime::currentDateTime().toString("HH:mm:ss"), id.left(40), action));
    if (action == "run_command")
        appendCommandStream(args["shell"].toString() + "> " + args["command"].toString().left(2048) + "\n");
    else if (action == "keyboard")
        appendCommandStream("Keyboard input (contents omitted)\n");
    else
        appendCommandStream(QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)).left(2048) +
                            "\n");
    auto reject = [&](const QString &error) {
        appendCommandStream("Rejected: " + error + "\n");
        log("Remote command rejected: " + action.left(40) + " - " + error);
        server.replyCommand(session, id, false, error);
    };
    const auto permission = WindowsCommands::permission(action);
    const auto invalid = WindowsCommands::validate(action, args);
    if (!invalid.isEmpty()) {
        reject(invalid);
        return;
    }
    if (!controlPermissions()[permission].toBool()) {
        reject("Enable this remote-control permission on the Windows Modules page first");
        return;
    }
    auto &job = action == "run_command" ? shellJob : commandJob;
    if (job.isRunning()) {
        reject(action == "run_command" ? "Another shell command is still running"
                                       : "Another Windows command is still running");
        return;
    }
    auto lease = server.commandLease(session);
    if (!lease || !lease->load())
        return;
    const bool disruptive = QStringList{"sleep", "hibernate", "shutdown", "reboot"}.contains(action);
    if (disruptive)
        server.replyCommand(
            session, id, true,
            "Accepted; Windows may disconnect before completion. Check local diagnostics if it does not proceed.");
    const bool testing = testMode;
    auto epoch = commandEpoch;
    const auto generation = epoch->load();
    log("Remote command accepted: " + action + (testing ? " (test mode; no OS action)" : ""));
    job.onStatus = [this, session, id, action, disruptive](QString error) {
        if (action == "run_command" && !error.isEmpty()) {
            commandStreamTimer.stop();
            flushCommandStream();
        }
        if (!error.isEmpty()) {
            log("Remote command failed: " + action + " - " + error);
            if (!disruptive)
                server.replyCommand(session, id, false, error);
        }
    };
    const auto launchBy = qMin(startBy, QDeadlineTimer(5000, Qt::PreciseTimer));
    if (action == "run_command") {
        auto streamBuffer = commandStreamBuffer;
        commandStreamTimer.start();
        shellJob.submit(
            [lease, epoch, generation, launchBy, testing, args, streamBuffer] {
                auto cancelled = [lease, epoch, generation] { return !lease->load() || epoch->load() != generation; };
                if (cancelled() || launchBy.hasExpired())
                    return QJsonObject{{"error", "Command cancelled before launch"}};
                if (testing)
                    return QJsonObject{{"stdout", ""},       {"stderr", ""},       {"exit_code", 0},
                                       {"timed_out", false}, {"cancelled", false}, {"truncated", false}};
                return ShellCommand::run(args, cancelled, [streamBuffer](bool isError, const QString &text) {
                    if (text.isEmpty())
                        return;
                    QMutexLocker lock(&streamBuffer->mutex);
                    streamBuffer->pending =
                        (streamBuffer->pending + (isError ? "[stderr] " : "") + text).right(65536);
                }, launchBy);
            },
            [this, session, id](QJsonObject result) {
                commandStreamTimer.stop();
                flushCommandStream();
                const auto error = result.value("error").toString();
                appendCommandStream(error.isEmpty()
                                        ? QString("\n[exit %1; timeout=%2; cancelled=%3; truncated=%4]\n")
                                              .arg(result["exit_code"].toDouble())
                                              .arg(result["timed_out"].toBool())
                                              .arg(result["cancelled"].toBool())
                                              .arg(result["truncated"].toBool())
                                        : "Error: " + error + "\n");
                log(error.isEmpty()
                        ? QString(
                              "Shell command finished: exit %1; timeout=%2; cancelled=%3; output truncated=%4")
                              .arg(result["exit_code"].toDouble())
                              .arg(result["timed_out"].toBool())
                              .arg(result["cancelled"].toBool())
                              .arg(result["truncated"].toBool())
                        : "Shell command failed: " + error);
                server.replyCommand(session, id, error.isEmpty(), error.isEmpty() ? "Completed" : error,
                                    result);
            });
        return;
    }
    commandJob.submit(
        [lease, epoch, generation, launchBy, testing, disruptive, action, args] {
            if (!lease->load() || epoch->load() != generation || launchBy.hasExpired())
                return QString("Command cancelled: session, permission or deadline changed");
            if (testing)
                return QString();
            // Give the accepted reply a short opportunity to drain before suspend/shutdown.
            if (disruptive) {
                QThread::msleep(250);
                if (!lease->load() || epoch->load() != generation || launchBy.hasExpired())
                    return QString("Command cancelled");
            }
            return WindowsCommands::execute(action, args, [=] {
                return !lease->load() || epoch->load() != generation || launchBy.hasExpired();
            });
        },
        [this, session, id, action, disruptive](QString error) {
            appendCommandStream(action + (error.isEmpty() ? " completed\n" : " failed: " + error + "\n"));
            log("Remote command " + action + (error.isEmpty() ? " completed" : " failed: " + error));
            if (!disruptive)
                server.replyCommand(session, id, error.isEmpty(), error.isEmpty() ? "Completed" : error);
            if (error.isEmpty())
                refreshAfterWindowsCommand(action);
        });
}

void Controller::refreshAfterWindowsCommand(const QString &action) {
    // Volume, mute, lock and screen state already have native notifications.
    // Coalesce bursts without advancing inventory or slow-source deadlines.
    const auto permission = WindowsCommands::permission(action);
    if (permission == "power_plan") {
        invalidatePowerState();
        publish();
    } else if (permission == "media" && !action.startsWith("volume") && action != "mute")
        mediaSchedule.invalidate();
    else
        return;
    if (!windowsJobsTimer.isActive() || windowsJobsTimer.remainingTime() > 150)
        windowsJobsTimer.start(150);
}

void Controller::appendCommandStream(const QString &text) {
    commandStreamText = (commandStreamText + text).right(65536);
    emit commandStreamChanged();
}

void Controller::flushCommandStream() {
    QString text;
    {
        QMutexLocker lock(&commandStreamBuffer->mutex);
        text.swap(commandStreamBuffer->pending);
    }
    if (!text.isEmpty())
        appendCommandStream(text);
}

void Controller::clearCommandStream() {
    {
        QMutexLocker lock(&commandStreamBuffer->mutex);
        commandStreamBuffer->pending.clear();
    }
    commandStreamText.clear();
    emit commandStreamChanged();
}

namespace {
// 100 maximum-length entity IDs plus the command envelope fit in 32 KiB.
constexpr int cleanupPageSize = 100;
constexpr int cleanupReviewMs = 110000;
}

void Controller::clearCleanupToken() {
    entityCleanupToken.clear();
    entityCleanupSession.clear();
    entityCleanupCount = 0;
    entityCleanupPreviewClock.invalidate();
}

QString Controller::previewEntityCleanup(const QString &installation, bool disabledOnly) {
    if (entityCleanupState.value("busy").toBool())
        return {};
    entityCleanupInstallation = installation;
    if (installation.isEmpty() && installations().size() == 1)
        entityCleanupInstallation = installations().first().toMap().value("id").toString();
    clearCleanupToken();
    entityCleanupDisabledOnly = disabledOnly;
    entityCleanupReview = QUuid::createUuid().toString(QUuid::Id128);
    sendEntityCleanup("preview");
    return entityCleanupReview;
}

void Controller::dismissEntityCleanup(const QString &review) {
    // A removal already sent to HA may have taken effect. Wait for its reply even
    // if the dialog closes, and never replace it with a second operation.
    if (review.isEmpty() || review != entityCleanupReview || entityCleanupRequest.value("operation") == "remove")
        return;
    const bool waiting = !entityCleanupRequest.isEmpty();
    entityCleanupRequest = {};
    entityCleanupReview.clear();
    entityCleanupInstallation.clear();
    clearCleanupToken();
    entityCleanupState.clear();
    emit entityCleanupChanged();
    if (waiting)
        publish();
}

void Controller::expireDisconnectedCleanup() {
    if (entityCleanupSession.isEmpty() || server.installationForSession(entityCleanupSession) == entityCleanupInstallation)
        return;
    const bool removing = entityCleanupRequest.value("operation") == "remove";
    entityCleanupRequest = {};
    clearCleanupToken();
    entityCleanupState = {{"message", removing
        ? tr("The connection changed during cleanup. Check Home Assistant before requesting another preview.")
        : tr("The connection changed. Request a fresh preview before removing entities.")}};
    emit entityCleanupChanged();
    publish();
}

bool Controller::cleanupReviewValid(const QString &review) {
    if (review.isEmpty() || review != entityCleanupReview || entityCleanupState.value("busy").toBool())
        return false;
    expireDisconnectedCleanup();
    if (entityCleanupToken.isEmpty() || entityCleanupState.value("status") != "preview")
        return false;
    if (!entityCleanupPreviewClock.isValid() || entityCleanupPreviewClock.elapsed() >= cleanupReviewMs) {
        clearCleanupToken();
        entityCleanupState = {{"message", tr("Request a fresh preview before removing entities.")}};
        emit entityCleanupChanged();
        return false;
    }
    return entityCleanupCount > 0;
}

void Controller::requestCleanupPage(const QString &review, int page) {
    if (cleanupReviewValid(review) && page >= 0 && page < entityCleanupState.value("pages").toInt()
        && page != entityCleanupState.value("page").toInt())
        sendEntityCleanup("page", page);
}

void Controller::confirmEntityCleanup(const QString &review) {
    if (cleanupReviewValid(review))
        sendEntityCleanup("remove");
}

void Controller::sendEntityCleanup(const QString &operation, int page) {
    if (selected.size() > PublishingPolicy::maximumWireReadings) {
        clearCleanupToken();
        entityCleanupState = {{"message", tr("Entity cleanup needs the complete selection. Reduce the number of "
                                             "selected readings to %1 and preview again.")
                                              .arg(QLocale().toString(PublishingPolicy::maximumWireReadings))}};
        emit entityCleanupChanged();
        return;
    }
    const auto state = installationStates.value(entityCleanupInstallation);
    const auto scope = state.value("scope").toString();
    if (entityCleanupInstallation.isEmpty() || state.value("clients").toInt() == 0 ||
        (scope != "local" && scope != "hybrid")) {
        clearCleanupToken();
        entityCleanupState = {{"message",
                              "Choose a connected installation using local sharing before cleaning up. "
                              "Cloud-only sharing does not include the complete sensor selection."}};
        emit entityCleanupChanged();
        return;
    }
    const auto id = QUuid::createUuid().toString(QUuid::Id128);
    entityCleanupRequest = {{"id", id}, {"operation", operation}, {"token", entityCleanupToken},
                            {"review_version", 2}, {"disabled_only", entityCleanupDisabledOnly}, {"page", page}};
    entityCleanupState = {{"busy", true}, {"message", "Waiting for Home Assistant…"}};
    emit entityCleanupChanged();
    publish();
    QTimer::singleShot(20000, this, [this, id] {
        if (entityCleanupRequest.value("id") != id || !entityCleanupState.value("busy").toBool())
            return;
        entityCleanupRequest = {};
        clearCleanupToken();
        entityCleanupState = {
            {"message",
             "No reply from Home Assistant. Use the updated integration with local sharing. If removal was requested, check Home Assistant before retrying."}};
        emit entityCleanupChanged();
        publish();
    });
}

void Controller::handleEntityCleanupResult(const QString &session, const QJsonObject &command) {
    const auto args = command["args"].toObject();
    const auto status = args["status"].toString();
    const auto operation = entityCleanupRequest.value("operation").toString();
    const bool firstPage = operation == "preview";
    const bool expected = !session.isEmpty() && server.installationForSession(session) == entityCleanupInstallation &&
                          entityCleanupState.value("busy").toBool() && args["request_id"].isString() &&
                          args["request_id"] == entityCleanupRequest.value("id") &&
                          (firstPage || entityCleanupSession == session);
    if (!expected) {
        server.replyCommand(session, command["id"].toString(), false, "Cleanup reply is no longer expected.");
        return;
    }
    const int page = entityCleanupRequest.value("page").toInt();
    const int count = args["count"].toInt(-1);
    const auto token = args["token"].toString();
    bool valid = count >= 0 && count <= 100000 &&
                 (status == "error" || ((firstPage || operation == "page") && status == "preview") ||
                  (operation == "remove" && status == "removed" && count <= entityCleanupCount));
    QStringList entities;
    if (status == "preview") {
        const auto rows = args["entities"].toArray();
        const int offset = page * cleanupPageSize;
        valid = valid && args["review_version"].toInt() == 2 && args["page"].toInt(-1) == page &&
                args["disabled_only"] == entityCleanupDisabledOnly &&
                QRegularExpression("^[a-f0-9]{32}$").match(token).hasMatch() &&
                (firstPage || (token == entityCleanupToken && count == entityCleanupCount &&
                               entityCleanupPreviewClock.isValid() && entityCleanupPreviewClock.elapsed() < cleanupReviewMs)) &&
                args["entities"].isArray() && rows.size() == qMin(cleanupPageSize, count - offset);
        static const QRegularExpression entityId(R"(^[a-z_]+\.[a-z0-9_]+\z)");
        for (const auto &item : rows) {
            const auto name = item.toString();
            valid = valid && name.size() <= 255 && entityId.match(name).hasMatch() && !entities.contains(name);
            entities << name;
        }
    }
    entityCleanupRequest = {};
    if (!valid) {
        clearCleanupToken();
        entityCleanupState = {{"message", operation == "remove"
            ? tr("Could not verify the removal result. Check Home Assistant before trying again.")
            : tr("Could not verify the complete preview. Update the WHAT integration and request a fresh preview.")}};
        server.replyCommand(session, command["id"].toString(), false, "Invalid cleanup result.");
        emit entityCleanupChanged();
        publish();
        return;
    }
    entityCleanupState = {{"busy", false}, {"status", status}, {"count", count}, {"entities", entities.join('\n')}};
    if (status == "preview") {
        if (firstPage) {
            entityCleanupToken = token;
            entityCleanupSession = session;
            entityCleanupCount = count;
        }
        // Each verified page extends the idle window for this same frozen list.
        entityCleanupPreviewClock.start();
        QTimer::singleShot(cleanupReviewMs, Qt::PreciseTimer, this, [this, review = entityCleanupReview] {
            cleanupReviewValid(review);
        });
        entityCleanupState["page"] = page;
        entityCleanupState["pages"] = (count + cleanupPageSize - 1) / cleanupPageSize;
        entityCleanupState["message"] = count == 0 ? tr("Nothing to remove.")
            : entityCleanupDisabledOnly ? tr("%1 disabled entities. Removing them frees no enabled slots.").arg(count)
                                        : tr("%1 enabled entities. Removal can free up to %1 slots.").arg(count);
    } else {
        clearCleanupToken();
        entityCleanupState["message"] = status == "removed"
            ? tr("Removed %1 stale or unshared entities.").arg(count)
            : tr("Home Assistant could not complete cleanup. Request a fresh preview using local sharing.");
    }
    // The dialog renders plain text. Keep HA's reason instead of hiding it behind a generic error.
    if (status == "error" && !args["message"].toString().trimmed().isEmpty())
        entityCleanupState["message"] = args["message"].toString().left(512);
    server.replyCommand(session, command["id"].toString(), true, "Cleanup result received.");
    log(status == "removed" ? QString("Home Assistant entity cleanup removed %1 entries").arg(count)
        : status == "error" ? "Home Assistant entity cleanup failed"
                            : "Home Assistant entity cleanup preview received");
    emit entityCleanupChanged();
    publish();
}
