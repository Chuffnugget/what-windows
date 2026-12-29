#include "comms/NetworkService.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QImageReader>
#include <QHostInfo>
#include <QJsonDocument>
#include <QDateTime>
#include <QJsonArray>
#include <QMutexLocker>
#include <QPointer>
#include <openssl/crypto.h>
#include <QUuid>
#include <QRegularExpression>
#include <QUrl>
#include <cmath>
#include <algorithm>
#include <utility>
#include <QRandomGenerator>

namespace {
bool validCameraJpeg(QStringView image) {
    if (!DesktopCameraFlow::validUri(image)) return false;
    auto bytes = QByteArray::fromBase64Encoding(image.sliced(DesktopCameraFlow::prefix.size()).toLatin1(),
                                                QByteArray::AbortOnBase64DecodingErrors);
    if (!bytes || bytes.decoded.size() > DesktopCameraFlow::maxJpegBytes ||
        !bytes.decoded.endsWith("\xff\xd9"))
        return false;
    // Inspect only the JPEG header here. No pixel decoding on the network
    // thread, and the tile can never request an unbounded image allocation.
    QBuffer buffer(&bytes.decoded);
    if (!buffer.open(QIODevice::ReadOnly)) return false;
    QImageReader reader(&buffer, "jpeg");
    reader.setAutoDetectImageFormat(false);
    const auto size = reader.size();
    return !size.isEmpty() && size.width() <= DesktopCameraFlow::maxWidth
                           && size.height() <= DesktopCameraFlow::maxHeight;
}

// Apply Lovelace's structural limits before converting untrusted JSON to a
// QVariant tree. Card and widget budgets apply later to the selected views.
bool boundedDashboard(const QJsonValue &value, int &remaining, int depth = 0) {
    if (--remaining < 0 || (depth >= 32 && (value.isObject() || value.isArray()))) return false;
    if (value.isObject()) {
        const auto object = value.toObject();
        if (object.size() > 4096) return false;
        remaining -= int(object.size());
        for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
            const auto key = it.key();
            if (key.isEmpty() || key.size() > 1024 || key.contains(QChar::Null) || !key.isValidUtf16() ||
                key == "<<" || key == "__proto__" || key == "constructor" || key == "prototype" ||
                !boundedDashboard(it.value(), remaining, depth + 1)) return false;
        }
    } else if (value.isArray()) {
        for (const auto &item : value.toArray())
            if (!boundedDashboard(item, remaining, depth + 1)) return false;
    } else if (value.isString()) {
        const auto text = value.toString();
        return !text.contains(QChar::Null) && text.isValidUtf16();
    } else if (value.isDouble()) {
        return std::abs(value.toDouble()) <= 9007199254740991.0;
    }
    return true;
}
}

DesktopDashboardRead::Status DesktopDashboardRead::receive(const QJsonObject &data, QVariantMap &result) {
    int remaining = 50000;
    if (listing) {
        const auto boards = data["dashboards"].toArray();
        if (!data["dashboards"].isArray() || boards.size() > 256 || !boundedDashboard(boards, remaining))
            return Status::Invalid;
        QSet<QString> paths;
        for (const auto &item : boards) {
            const auto row = item.toObject();
            const auto path = row["url_path"].toString();
            const auto title = row["title"].toString();
            if (!validPath(row["url_path"]) || paths.contains(path) || title.trimmed().isEmpty() ||
                title.size() > 256 || title.toUcs4().size() > 128) return Status::Invalid;
            paths.insert(path);
        }
        result.insert("dashboards", boards.toVariantList());
        return Status::Complete;
    }

    constexpr int chunkLimit = 192 * 1024;
    constexpr int byteLimit = 2 * 1024 * 1024;
    constexpr int partLimit = (byteLimit + chunkLimit - 1) / chunkLimit;
    const int total = data["parts"].toInt(-1);
    const auto chunk = data["chunk"].toString();
    if (data["part"].toInt(-1) != next || total < 1 || total > partLimit || (parts && total != parts) ||
        chunk.isEmpty() || chunk.size() % 4 || chunk.size() > chunkLimit / 3 * 4) return Status::Invalid;
    const auto encoded = chunk.toLatin1();
    const auto decoded = QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || decoded.decoded.toBase64() != encoded || bytes.size() + decoded.decoded.size() > byteLimit)
        return Status::Invalid;
    parts = total;
    bytes.append(decoded.decoded);
    if (++next < parts) return Status::Pending;

    // A part may end mid-codepoint. Parse UTF-8 only after joining the bytes.
    const auto object = QJsonDocument::fromJson(bytes).object();
    const auto views = object["views"].toArray();
    if (views.isEmpty() || !boundedDashboard(object, remaining)) return Status::Invalid;
    for (const auto &view : views)
        if (!view.isObject()) return Status::Invalid;
    result = object.toVariantMap();
    return Status::Complete;
}

void NetworkWorker::initialize() {
    mqtt = new MqttBridge(this);
    connect(mqtt, &MqttBridge::peerReady, this, &NetworkWorker::attachPeer);
    connect(mqtt, &MqttBridge::status, this, &NetworkWorker::diagnostic);
    connect(mqtt, &MqttBridge::diagnostic, this, &NetworkWorker::diagnostic);
    connect(mqtt, &MqttBridge::status, this, &NetworkWorker::mqttState);
    connect(mqtt, &MqttBridge::progress, this, [this](QString phase, int retryMs) {
        emit connectionProgress("mqtt", phase, retryMs);
    });
    remoteRetry = new QTimer(this);
    remoteRetry->setSingleShot(true);
    connect(remoteRetry, &QTimer::timeout, this, &NetworkWorker::connectRemote);
    statsClock.start();
    publishClock.start();
    server = new QWebSocketServer("WHAT", QWebSocketServer::SecureMode, this);
    server->setMaxPendingConnections(8);
    server->setHandshakeTimeout(5000);
    timer = new QTimer(this);
    timer->setInterval(5000);
    connect(timer, &QTimer::timeout, this, [this] { publish(); });
    flush = new QTimer(this);
    flush->setSingleShot(true);
    flush->setInterval(50);
    connect(flush, &QTimer::timeout, this, [this] { publish(); });
    connect(server, &QWebSocketServer::newConnection, this, &NetworkWorker::accept);
    feedbackTimer = new QTimer(this);
    feedbackTimer->setInterval(5000);
    connect(feedbackTimer, &QTimer::timeout, this, &NetworkWorker::probeHomeAssistant);
    feedbackTimer->start();
    lookupTimer = new QTimer(this);
    lookupTimer->setSingleShot(true);
    lookupTimer->setInterval(100);
    connect(lookupTimer, &QTimer::timeout, this, &NetworkWorker::probeHomeAssistant);
}

void NetworkWorker::setEntityLookup(QString reading, QStringList keys) {
    for (auto *installation : installations)
        installation->setEntityLookup(reading, keys);
    lookupReading = reading;
    lookupKeys = keys;
    // Coalesce rapid row changes and discard responses for the previous row.
    for (auto &peer : feedbackPeers) {
        peer.nonce.clear();
        peer.due = false;
    }
    lookupTimer->start();
}

void NetworkWorker::refreshEntityLimit() {
    // Concurrent connections can report different counts. Keep the highest fresh
    // count and its own limit together, independent of the order replies arrive.
    int enabled = 0, limit = 0;
    for (auto it = feedbackPeers.cbegin(); it != feedbackPeers.cend(); ++it) {
        if (!it->entityLimit || it->entityLimitExpiry.hasExpired() || !isActiveInstallationPeer(it.key()))
            continue;
        if (it->enabledEntities > enabled || (it->enabledEntities == enabled && it->entityLimit < limit)) {
            enabled = it->enabledEntities;
            limit = it->entityLimit;
        }
    }
    updateInstallationState({{"haEnabledEntities", enabled}, {"haEntityLimit", limit}});
}

void NetworkWorker::probeHomeAssistant() {
    bool expired = false;
    for (auto &probe : feedbackPeers) {
        probe.due = true;
        // A backed-up transport may never send the next probe.
        if (probe.entityLimit && probe.entityLimitExpiry.hasExpired()) {
            probe.entityLimit = 0;
            expired = true;
        }
    }
    if (expired)
        refreshEntityLimit();
    sendPendingProbes();
}

void NetworkWorker::sendPendingProbes(int timeoutMs) {
    if (stopped)
        return;
    // A failed send may synchronously disconnect a peer and remove its state.
    const auto peers = feedbackPeers.keys();
    for (auto *peer : peers) {
        if (!feedbackPeers.contains(peer))
            continue;
        auto &probe = feedbackPeers[peer];
        if (!probe.due || !authenticated.contains(peer) || !isActiveInstallationPeer(peer)
            || peer->closed || peer->bytesToWrite())
            continue;
        if (!probe.nonce.isEmpty()) {
            if (probe.sent.elapsed() < timeoutMs)
                continue;
            emit entityLookupResult(probe.reading, {}, tr("Home Assistant did not reply. Retrying…"));
            if (diagnosticsEnabled)
                emit diagnostic(QString("%1 debug: application reply timeout; elapsed_ms=%2")
                                    .arg(peer->mqtt ? "MQTT" : "WebSocket").arg(probe.sent.elapsed()));
        }
        probe.nonce = QUuid::createUuid().toString(QUuid::Id128);
        probe.reading = lookupReading;
        probe.sent.restart();
        probe.due = false;
        const QJsonObject request{{"type", "ui_probe"}, {"id", probe.nonce},
                                  {"keys", QJsonArray::fromStringList(lookupKeys)}};
        peer->sendTextMessage(QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact)));
    }
}

void NetworkWorker::configure(QString id, QString secret, QSslConfiguration ssl) {
    appliedIdentity = control->identityGeneration.load();
    if (token != secret)
        for (auto &client : commandClients)
            *client.alive = false;
    if (token != secret) {
        const auto old = authenticated;
        for (auto *s : old)
            s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Pairing identity changed");
    }
    device = id;
    token = secret;
    server->setSslConfiguration(ssl);
    for (auto *installation : installations)
        installation->configure(device, installation->installationOptions["token"].toString(), ssl);
    if (!stopped)
        mqtt->configure(mqttOptions, device, token);
}

bool NetworkWorker::listen(QHostAddress address, quint16 port) {
    const bool ok = server->listen(address, port);
    error = server->errorString();
    if (ok) {
        stopped = false;
        timer->start();
        for (auto *installation : installations)
            installation->startInstallation();
        mqtt->configure(mqttOptions, device, token);
        if (!remoteUrl.isEmpty()) {
            remoteRetry->start(1500);
            emit connectionProgress("remote", "retrying", remoteRetry->interval());
        }
    }
    return ok;
}

void NetworkWorker::stop() {
    stopped = true;
    changeDesktopPeer(nullptr);
    for (auto *installation : installations)
        installation->stop();
    const auto pending = pendingPairings;
    for (auto *socket : pending)
        socket->abort();
    mqtt->stop();
    emit connectionProgress("mqtt", "disabled");
    emit connectionProgress("remote", "disabled");
    remoteRetry->stop();
    retireRemoteSocket();
    for (auto &client : commandClients)
        *client.alive = false;
    timer->stop();
    if (transportDeadline)
        transportDeadline->stop();
    flush->stop();
    server->close();
    const auto old = clients;
    for (auto *s : old)
        s->abort();
}

void NetworkWorker::setSnapshot(QJsonObject value) {
    for (auto *installation : installations)
        installation->setSnapshot(value);
    latest = managedInstallations ? value : installationSnapshot(value);
    receivedAt.restart();
    // Batch samples for up to 50 ms. Restarting the timer on every sample would
    // delay delivery indefinitely while readings keep arriving.
    if (!stopped && (!flush->isActive() || flush->remainingTime() > 50))
        flush->start(50);
}

void NetworkWorker::replaceSnapshot(QJsonObject value) {
    for (auto *installation : installations) {
        installation->replaceSnapshot(value);
        installation->appliedGeneration = appliedGeneration;
    }
    if (managedInstallations) {
        latest = value;
        receivedAt.restart();
        return;
    }
    pendingEvents.clear();
    publishingPolicies.clear();
    // Discard buffered data from the previous policy. Camera acknowledgements
    // carry no PC readings, so a queue containing only those can drain.
    const auto old = authenticated;
    for (auto *s : old)
        if (s->hasBufferedPayload())
            s->abort();
    setSnapshot(value);
}

void NetworkWorker::eventSnapshot(QJsonObject value) {
    for (auto *installation : installations)
        installation->eventSnapshot(value);
    if (managedInstallations) {
        latest = value;
        receivedAt.restart();
        return;
    }
    // Keep current data for the next normal heartbeat without scheduling
    // a second, unfiltered flush for this event.
    const int allScopes = value.take("_event_scopes").toInt(3);
    const int readingScopes = value.take("_reading_event_scopes").toInt(allScopes);
    const int scopes = !installationId.isEmpty() && !installationOptions["controls"].toBool(true)
                           ? readingScopes : allScopes;
    latest = installationSnapshot(value);
    receivedAt.restart();
    const auto old = authenticated;
    for (auto *s : old) {
        if (!(scopes & (s->cloud ? 2 : 1)) || !isActiveInstallationPeer(s))
            continue;
        if (pendingEvents[s].size() >= 32) {
            emit diagnostic("Slow Home Assistant client exceeded event queue; reconnecting for a full resync");
            s->abort();
            continue;
        }
        pendingEvents[s].enqueue(latest);
    }
    publish(scopes);
}

void NetworkWorker::setInterval(int ms) {
    for (auto *installation : installations)
        installation->setInterval(ms);
    if (timer->interval() != ms)
        timer->setInterval(ms);
}

void NetworkWorker::publish(int scopes, WirePeer *only) {
    if (stopped || (installationAlive && !installationAlive->load()))
        return;
    if (control->generation.load() != appliedGeneration || latest.isEmpty() || authenticated.isEmpty())
        return;
    auto data = latest;
    const auto elapsed = receivedAt.isValid() ? receivedAt.elapsed() / 1000 : 0;
    data["sample_age"] = latest["sample_age"].toDouble() + elapsed;
    // Do not re-publish stale snapshots indefinitely if the producer/UI stalls.
    if (elapsed > qMax(15, latest["publish_seconds"].toInt() * 3)) {
        const auto old = authenticated;
        for (auto *s : old)
            s->abort();
        return;
    }
    const auto old = authenticated;
    for (auto *s : old) {
        if ((only && only != s) || !(scopes & (s->cloud ? 2 : 1)))
            continue;
        if (!isActiveInstallationPeer(s) && lastFrames.contains(s))
            continue; // The candidate gets one validation snapshot, not a second live stream.
        if (s->bytesToWrite() > 0) {
            if (!blockedSince.contains(s))
                blockedSince[s].start();
            if (blockedSince[s].elapsed() > 30000)
                s->abort();
            continue; // One outstanding frame; later ticks use the newest snapshot.
        }
        blockedSince.remove(s);
        const bool event = !pendingEvents[s].isEmpty();
        const auto client = commandClients.constFind(s);
        auto frame = publishingPolicies[s].apply(event ? pendingEvents[s].head() : data, s->cloud,
                                                 publishClock.elapsed(), event,
                                                 client == commandClients.cend() ? QString() : client->session);
        // A held change can suppress the entire frame. Account for it before
        // the no-op delta check, separately from successful sends below.
        publishingStats.suppress(publishClock.elapsed(), publishingPolicies[s].suppressedChanges());
        // Event frames also need current diagnostics; they may have been queued
        // before another installation changed state.
        if (!installationId.isEmpty()) {
            const auto *owner = qobject_cast<NetworkWorker *>(parent());
            frame["connections"] = owner->installationDiagnostics;
            frame["connection_options"] = installationSnapshot({{"_metadata", true}})["connection_options"];
            if (transportPeers.contains(s))
                frame["connection_config"] = installationConnectionConfig(s);
        }
        const int due = publishingPolicies[s].nextWake();
        if (due && (!flush->isActive() || flush->remainingTime() > due))
            flush->start(due);
        auto metadata = frame;
        for (auto key : {"sensors", "sample_time", "sample_age"})
            metadata.remove(key);
        const auto icue = frame.value("icue").toObject();
        const auto automation = frame.value("icue_automation").toObject();
        QJsonObject current;
        for (const auto &row : frame["sensors"].toArray())
            current.insert(row.toObject()["id"].toString(), row);
        if (deltaClients.contains(s)) {
            const int sequence = sequences.value(s) + 1;
            frame["sequence"] = sequence;
            const auto previousMetadata = lastMetadata.value(s);
            const auto cachedKeys = metadataDeltaKeys.value(s);
            // A fresh snapshot explicitly revokes previously shared metadata.
            const bool resetMetadata = std::any_of(cachedKeys.cbegin(), cachedKeys.cend(), [&](const QString &key) {
                return previousMetadata.contains(key) && !metadata.contains(key);
            });
            if (baselines.contains(s) && !resetMetadata) {
                frame["type"] = "delta";
                frame["base_sequence"] = sequences.value(s);
                QJsonArray changed, removed;
                const auto previous = baselines.value(s);
                for (auto it = current.begin(); it != current.end(); ++it)
                    if (!previous.contains(it.key()) || previous.value(it.key()) != it.value())
                        changed.append(it.value());
                for (auto it = previous.begin(); it != previous.end(); ++it)
                    if (!current.contains(it.key()))
                        removed.append(it.key());
                frame["sensors"] = changed;
                frame["removed"] = removed;
                if (icueBaselines.contains(s) && icueBaselines[s] == icue)
                    frame.remove("icue");
                if (automationBaselines.contains(s) && automationBaselines[s] == automation)
                    frame.remove("icue_automation");
                for (const auto &key : cachedKeys)
                    if (previousMetadata.value(key) == metadata.value(key))
                        frame.remove(key);
            }
        }
        if (frame["type"] == "delta" && frame["sensors"].toArray().isEmpty() &&
            frame["removed"].toArray().isEmpty() && !frame.contains("icue") &&
            !frame.contains("icue_automation") && !event && lastMetadata.value(s) == metadata &&
            publishClock.elapsed() - lastFrames.value(s) >= 0 &&
            publishClock.elapsed() - lastFrames.value(s) < timer->interval())
            continue;
        // Fresh timing belongs to this send, not the cached sensor snapshot.
        // Receivers re-anchor deadlines so independent monotonic clocks cannot
        // accumulate drift over a connection lasting days or weeks.
        frame["sent_at"] = QDateTime::currentMSecsSinceEpoch() / 1000.0;
        if (commandClients.contains(s) && commandClients[s].relativeDeadlines)
            frame["session_ms"] = double(commandClients[s].clock.elapsed());
        const auto wireBytes = QJsonDocument(frame).toJson(QJsonDocument::Compact);
        if (wireBytes.size() > 8 * 1024 * 1024) {
            emit diagnostic("Snapshot exceeds protocol limit; reduce shared readings.");
            s->abort();
            continue;
        }
        if (control->generation.load() != appliedGeneration ||
            (installationAlive && !installationAlive->load()))
            return;
        if (s->sendTextMessage(QString::fromUtf8(wireBytes)) < 0) {
            s->abort();
            continue;
        }
        const auto publishedRows = frame.value("sensors").toArray();
        const bool delta = frame.value("type") == "delta";
        publishingStats.sent(publishClock.elapsed(), wireBytes.size(), publishedRows,
                             !baselines.contains(s), delta, delta ? QJsonObject{} : baselines.value(s));
        if (s->mqtt)
            mqtt->recordFrame(frame["type"] == "delta", frame["sensors"].toArray().size());
        icueBaselines[s] = icue;
        automationBaselines[s] = automation;
        baselines[s] = current;
        if (deltaClients.contains(s))
            sequences[s] = frame["sequence"].toInt();
        if (event)
            pendingEvents[s].dequeue();
        lastMetadata[s] = metadata;
        lastFrames[s] = publishClock.elapsed();
        ++frameCount;
        byteCount += wireBytes.size();
        if (frame["type"] == "delta")
            ++deltaCount;
        emit transmitted();
    }
    if (statsClock.elapsed() >= 60000) {
        emit diagnostic(
            QString(
                "Stream totals: %1 frames (%2 delta), %3 KiB sent; %4 authenticated clients; heartbeat %5 s")
                .arg(frameCount)
                .arg(deltaCount)
                .arg(byteCount / 1024)
                .arg(authenticated.size())
                .arg(timer->interval() / 1000));
        statsClock.restart();
    }
}

void NetworkWorker::accept() {
    while (server->hasPendingConnections()) {
        auto *s = server->nextPendingConnection();
        if (managedInstallations) {
            acceptInstallation(s);
            continue;
        }
        if (clients.size() >= 8) {
            s->close();
            s->deleteLater();
            continue;
        }
        attachSocket(s);
    }
}

void NetworkWorker::updateTransportState() {
    bool local = false, cloud = false;
    QStringList versions;
    int mqttPeers = 0, apiPeers = 0;
    for (auto *socket : authenticated) {
        if (!isActiveInstallationPeer(socket))
            continue;
        socket->mqtt ? ++mqttPeers : ++apiPeers;
        if (socket->cloud)
            cloud = true;
        else
            local = true;
        QString version;
        if (socket->mqtt)
            version = socket->encrypted ? "MQTT TLS encrypted (version unavailable)" : "MQTT unencrypted";
        else
            switch (socket->sslConfiguration().sessionProtocol()) {
            case QSsl::TlsV1_2:
                version = "TLS 1.2";
                break;
            case QSsl::TlsV1_3:
                version = "TLS 1.3";
                break;
            default:
                version = "TLS (version unavailable)";
                break;
            }
        if (!socket->mqtt)
            version += " encrypted";
        if (!versions.contains(version))
            versions.append(version);
    }
    versions.sort();
    if (diagnosticsEnabled)
        emit diagnostic(QString("MQTT debug: active authenticated routes: MQTT=%1; Home Assistant API=%2; "
                                "local=%3; cloud=%4; preferred=%5")
                            .arg(mqttPeers).arg(apiPeers).arg(local).arg(cloud)
                            .arg(mqtt->preferred() ? "MQTT" : "Home Assistant API"));
    emit transportState(local && cloud ? "hybrid"
                        : cloud        ? "cloud"
                        : local        ? "local"
                                       : "none",
                        versions.join(" + "));
}

void NetworkWorker::attachSocket(QWebSocket *s) {
    attachPeer(new WirePeer(s, s == outbound, this));
}

void NetworkWorker::attachPeer(WirePeer *s) {
    clients.insert(s);
    s->setMaxAllowedIncomingFrameSize(32768);
    s->setMaxAllowedIncomingMessageSize(32768);
    QTimer::singleShot(5000, s, [this, s] {
        if (!authenticated.contains(s)) {
            if (diagnosticsEnabled)
                emit diagnostic(QString("%1 debug: protocol authentication timeout (5 s)")
                                    .arg(s->mqtt ? "MQTT" : "WebSocket"));
            s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Authentication timeout");
        }
    });
    connect(s, &WirePeer::disconnected, this, [this, s] {
        if (commandClients.contains(s)) {
            *commandClients[s].alive = false;
            {
                QMutexLocker lock(&control->mutex);
                control->leases.remove(commandClients[s].session);
                control->leaseIdentities.remove(commandClients[s].session);
                control->installationLeases.remove(commandClients[s].session);
            }
            const auto session = commandClients.take(s).session;
            emit commandSessionEnded(session);
        }
        publishingPolicies.remove(s);
        lastFrames.remove(s);
        lastMetadata.remove(s);
        pendingEvents.remove(s);
        deltaClients.remove(s);
        metadataDeltaKeys.remove(s);
        baselines.remove(s);
        icueBaselines.remove(s);
        automationBaselines.remove(s);
        sequences.remove(s);
        authenticated.remove(s);
        if (feedbackPeers.take(s).entityLimit)
            refreshEntityLimit();
        transportPeers.remove(s);
        desktopPeers.remove(s);
        if (desktopPeer == s)
            changeDesktopPeer(nullptr);
        emit feedbackSupport(!feedbackPeers.isEmpty());
        clients.remove(s);
        blockedSince.remove(s);
        s->deleteLater();
        emit clientCount(std::count_if(authenticated.begin(), authenticated.end(),
                                      [this](WirePeer *peer) { return isActiveInstallationPeer(peer); }), connections);
        updateTransportState();
    });
    connect(s, &WirePeer::bytesWritten, this, [this, s](qint64) {
        // A busy telemetry write must not postpone the check by another five seconds.
        // The due flag and outstanding nonce keep this bounded to one probe per peer.
        if (!s->bytesToWrite())
            sendPendingProbes();
        if (!s->bytesToWrite() && (!pendingEvents.value(s).isEmpty() || blockedSince.contains(s)))
            QTimer::singleShot(0, this, [this, peer = QPointer<WirePeer>(s)] {
                if (peer)
                    publish(3, peer.data());
            });
    });
    connect(s, &WirePeer::binaryMessageReceived, s,
            [s] { s->close(QWebSocketProtocol::CloseCodeDatatypeNotSupported); });
    connect(s, &WirePeer::textMessageReceived, this, [this, s](QString message) {
        const bool revoked = installationAlive && !installationAlive->load();
        if (revoked && (!desktopAlive || !desktopAlive->load() || !authenticated.contains(s)))
            return;
        const auto bytes = message.toUtf8();
        auto object = QJsonDocument::fromJson(bytes).object();
        if (bytes.size() > 32768 && !(desktopPeers.contains(s) && desktopPeer == s &&
                (object["type"] == "desktop_states" || object["type"] == "desktop_result" ||
                 (desktopCameraStreaming && object["type"] == "desktop_camera")))) {
            s->close(QWebSocketProtocol::CloseCodeTooMuchData, "Message too large");
            return;
        }
        if (authenticated.contains(s)) {
            if (s->closed || control->identityGeneration.load() != appliedIdentity)
                return;
            if (revoked || control->generation.load() != appliedGeneration) {
                // A PC control or publishing-policy change pauses telemetry and commands,
                // but does not invalidate the active HA-authorized Desktop route.
                // Dropping its one-shot ready or either in-flight frame can stall it.
                if (isActiveInstallationPeer(s))
                    receiveDesktopMessage(s, object);
                return;
            }
            if (object["type"] == "transport_activate" && !installationId.isEmpty()) {
                activateInstallationTransport(s, object);
                return;
            }
            if (!isActiveInstallationPeer(s)) {
                s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Connection is not active");
                return;
            }
            if (receiveDesktopMessage(s, object))
                return;
            if (object["type"] == "ui_feedback" && feedbackPeers.contains(s)) {
                auto &probe = feedbackPeers[s];
                if (probe.nonce.isEmpty() || object["id"].toString() != probe.nonce)
                    return;
                const auto entries = object["entities"].toArray();
                QStringList entities;
                static const QRegularExpression entityId("^[a-z_]{1,64}\\.[a-z0-9_]{1,255}$");
                if (!object["entities"].isArray() || entries.size() > 32) {
                    s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Invalid UI feedback");
                    return;
                }
                for (const auto &entry : entries) {
                    if (!entry.isString() || !entityId.match(entry.toString()).hasMatch()) {
                        s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Invalid entity ID");
                        return;
                    }
                    entities.append(entry.toString());
                }
                if (s->mqtt)
                    mqtt->recordFeedback(probe.sent.elapsed());
                probe.nonce.clear();
                // Home Assistant counts all enabled entities for this config entry,
                // including old ones. The PC's current selection cannot tell us this.
                const int enabled = object.value("ha_enabled_entities").toInt(-1);
                const int limit = object.value("ha_entity_limit").toInt();
                if (limit > 0 && enabled >= limit && probe.sent.elapsed() < feedbackTimeoutMs) {
                    probe.enabledEntities = enabled;
                    probe.entityLimit = limit;
                    probe.entityLimitExpiry.setRemainingTime(feedbackTimeoutMs);
                    refreshEntityLimit();
                } else if (probe.entityLimit) {
                    // A recovery or a reply without counts only clears this peer.
                    probe.entityLimit = 0;
                    refreshEntityLimit();
                }
                emit haCommunication(QDateTime::currentMSecsSinceEpoch());
                emit entityLookupResult(probe.reading, entities, entities.isEmpty()
                    ? "No Home Assistant entity is registered for this entry. It may be unshared or a local-only control."
                    : QString());
                sendPendingProbes();
                return;
            }
            if (!commandClients.contains(s)) {
                s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Commands were not negotiated");
                return;
            }
            auto &client = commandClients[s];
            const auto id = object["id"].toString();
            static const QRegularExpression commandId("^[a-zA-Z0-9_-]{1,64}$");
            static const QRegularExpression commandAction("^[a-z_]{1,32}$");
            if (!client.alive->load() || object["type"] != "command" ||
                !commandId.match(id).hasMatch() ||
                !commandAction.match(object["action"].toString()).hasMatch() ||
                !object["args"].isObject()) {
                s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Invalid command envelope");
                return;
            }
            if (!client.rate.isValid() || client.rate.elapsed() >= 10000) {
                client.rate.restart();
                client.count = 0;
            }
            const auto receivedAt = client.clock.elapsed();
            while (!client.seenOrder.isEmpty() && receivedAt - client.seenOrder.head().first > 120000)
                client.seen.remove(client.seenOrder.dequeue().second);
            // Reject the command, but keep the connection: dropping it would make every
            // entity unavailable just because a script or slider sent too much at once.
            if (++client.count > 30 || client.seen.size() >= 4096) {
                replyCommand(client.session, id, false, "Too many commands; wait a few seconds and try again");
                return;
            }
            // Legacy direct clients do not negotiate a comparable clock. Bound their queue
            // wait locally. New clients carry their actual remaining budget across threads.
            QDeadlineTimer startBy(5000, Qt::PreciseTimer);
            if (client.relativeDeadlines || s->mqtt || (s->socket == outbound && outbound)) {
                const auto key = client.relativeDeadlines ? "deadline_ms" : "expires_at";
                const auto expires = object[key].toDouble();
                const auto now = client.relativeDeadlines ? receivedAt : QDateTime::currentMSecsSinceEpoch();
                if (!object[key].isDouble() || !std::isfinite(expires) || expires <= now ||
                    expires > now + 60000) {
                    replyCommand(client.session, id, false, client.relativeDeadlines ? "Command deadline expired"
                        : "Expired command or clock mismatch; synchronise the PC and Home Assistant clocks or update both to support session-relative deadlines");
                    return;
                }
                startBy.setRemainingTime(qint64(expires - now), Qt::PreciseTimer);
            }
            if (client.seen.contains(id)) {
                replyCommand(client.session, id, false, "Duplicate command rejected");
                return;
            }
            if (!installationId.isEmpty() && !installationOptions["controls"].toBool(true) &&
                object["action"] != "entity_cleanup_result") {
                replyCommand(client.session, id, false, "Controls are disabled for this installation");
                return;
            }
            if (object["action"] == "display" && object["args"].toObject()["operation"] == "ddc") {
                const auto displays = latest.value("displays").toObject();
                object["_ddc_cloud"] = s->cloud;
                if (!displays["ddc_control_enabled"].toBool() || (s->cloud && !displays["ddc_cloud"].toBool())) {
                    replyCommand(client.session, id, false, "Monitor control is disabled for this connection");
                    return;
                }
            }
            if (object["action"] == "dynamic_lighting" && s->cloud &&
                !latest["dynamic_lighting"].toObject()["cloud"].toBool()) {
                replyCommand(client.session, id, false, "Dynamic Lighting cloud control is disabled.");
                return;
            }
            if (object["action"] == "wallpaper" && s->cloud &&
                !latest["wallpaper"].toObject()["cloud"].toBool()) {
                replyCommand(client.session, id, false, "Wallpaper Engine cloud control is disabled", {});
                return;
            }
            if (object["action"] == "voicemeeter" && s->cloud && !latest["voicemeeter"].toObject()["cloud"].toBool()) {
                replyCommand(client.session, id, false, "Voicemeeter cloud control is disabled");
                return;
            }
            if (object["action"] == "beacn" && s->cloud && !latest["beacn"].toObject()["cloud"].toBool()) {
                replyCommand(client.session, id, false, "BEACN cloud control is disabled");
                return;
            }
            object["_policy_generation"] = double(appliedGeneration);
            if (object["action"] == "flux") {
                const auto flux = latest.value("flux").toObject();
                object["_flux_cloud"] = s->cloud;
                if (!flux.value("control_enabled").toBool() || (s->cloud && !flux.value("cloud").toBool())) {
                    replyCommand(client.session, id, false, "Home Assistant f.lux control is disabled for this connection");
                    return;
                }
            }
            if (object["action"] == "custom_action") {
                // Overwrite any caller-supplied value with the authenticated transport scope.
                object["_custom_cloud"] = s->cloud;
                const auto custom = latest["custom"].toObject();
                if (s->cloud && (!custom["cloud"].toBool() || !custom["_cloud_actions"].toArray().contains(
                                                                  object["args"].toObject()["id"]))) {
                    replyCommand(client.session, id, false,
                                 "This saved command is not allowed over cloud connections");
                    return;
                }
            }
            client.seen.insert(id);
            client.seenOrder.enqueue({receivedAt, id});
            emit commandRequested(client.session, object, startBy);
            return;
        }
        const auto provided = object["token"].toString().toLatin1(), expected = token.toLatin1();
        if (object["type"] != "auth" || object["protocol"].toInt() != 2 ||
            provided.size() != expected.size() || expected.isEmpty() ||
            CRYPTO_memcmp(provided.data(), expected.data(), expected.size()) != 0) {
            if (diagnosticsEnabled)
                emit diagnostic(QString("%1 debug: protocol authentication rejected; expected protocol=2")
                                    .arg(s->mqtt ? "MQTT" : "WebSocket"));
            s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Authentication failed");
            return;
        }
        if (!installationId.isEmpty()) {
            const bool desired = s->mqtt == (installationOptions["type"] == "mqtt");
            if ((!isActiveInstallationPeer(s) && !desired)
                || (!isActiveInstallationPeer(s) && !object["transport_switch_v1"].toBool())) {
                s->close(QWebSocketProtocol::CloseCodePolicyViolated, "Use the selected connection and updated WHAT integration");
                return;
            }
            if (object["transport_switch_v1"].toBool())
                transportPeers.insert(s);
        }
        if (!s->cloud && !s->mqtt && outbound && isActiveInstallationPeer(s))
            outbound->abort();
        authenticated.insert(s);
        if (isActiveInstallationPeer(s))
            recordVerifiedTransport();
        if (object["desktop_v1"].toBool() && !installationId.isEmpty())
            desktopPeers.insert(s);
        if (object["ui_feedback_v1"].toBool())
            feedbackPeers.insert(s, {});
        emit feedbackSupport(!feedbackPeers.isEmpty());
        ++connections;
        auto *owner = qobject_cast<NetworkWorker *>(parent());
        (owner ? owner : this)->recordAuthentication(installationId);
        if (s->socket == outbound && outbound) {
            remoteDelay = 1000;
            emit remoteState("Connected remotely to Home Assistant");
        }
        updateTransportState();
        if (object["commands_v1"].toBool()) {
            CommandClient created;
            created.session = QUuid::createUuid().toString(QUuid::WithoutBraces);
            created.clock.start();
            created.relativeDeadlines = object["command_deadline_v1"].toBool();
            created.alive = std::make_shared<std::atomic_bool>(true);
            commandClients.insert(s, created);
            QMutexLocker lock(&control->mutex);
            const auto &client = commandClients[s];
            control->leases.insert(client.session, client.alive);
            control->leaseIdentities.insert(client.session, appliedIdentity);
            if (installationAlive)
                control->installationLeases.insert(client.session, installationAlive);
        }
        if (object["delta_v1"].toBool())
            deltaClients.insert(s);
        const bool metadataDeltas = deltaClients.contains(s) && object["metadata_delta_v1"].toBool();
        const bool fluxDeltas = deltaClients.contains(s) && object["flux_delta_v1"].toBool();
        if (metadataDeltas)
            metadataDeltaKeys[s] = {"selected_sensor_ids", "voicemeeter"};
        if (fluxDeltas)
            metadataDeltaKeys[s].append(QStringLiteral("flux"));
        if (s->mqtt)
            emit mqttState("MQTT authenticated Home Assistant session active");
        if (diagnosticsEnabled)
            emit diagnostic(QString("%1 debug: protocol authentication accepted; protocol=2; scope=%2; "
                                    "delta=%3; controls=%4; ui_feedback=%5")
                                .arg(s->mqtt ? "MQTT" : "WebSocket", s->cloud ? "cloud" : "local")
                                .arg(deltaClients.contains(s)).arg(commandClients.contains(s))
                                .arg(feedbackPeers.contains(s)));
        emit diagnostic(deltaClients.contains(s)
                            ? "Home Assistant connected: changed-reading stream (50 ms batch; separate heartbeat)"
                            : "Home Assistant connected: compatible full-snapshot stream");
        const QJsonObject hello{{"type", "hello"},
                                {"protocol", 2},
                                {"device_id", device},
                                {"name", QHostInfo::localHostName()},
                                {"app_version", QCoreApplication::applicationVersion()},
                                {"delta_v1", deltaClients.contains(s)},
                                {"metadata_delta_v1", metadataDeltas},
                                {"flux_delta_v1", fluxDeltas},
                                {"commands_v1", commandClients.contains(s)},
                                {"command_deadline_v1", commandClients.contains(s) && commandClients[s].relativeDeadlines},
                                {"ui_feedback_v1", feedbackPeers.contains(s)},
                                {"desktop_v1", desktopPeers.contains(s)},
                                {"transport_switch_v1", transportPeers.contains(s)}};
        s->sendTextMessage(QString::fromUtf8(QJsonDocument(hello).toJson(QJsonDocument::Compact)));
        // Send the initial snapshot once hello has drained, without building
        // a queue for slow clients. The periodic timer handles later frames.
        auto connection = std::make_shared<QMetaObject::Connection>();
        *connection = connect(s, &WirePeer::bytesWritten, this, [this, s, connection](qint64) {
            if (!s->bytesToWrite()) {
                disconnect(*connection);
                publish();
            }
        });
        emit clientCount(std::count_if(authenticated.begin(), authenticated.end(),
                                      [this](WirePeer *peer) { return isActiveInstallationPeer(peer); }), connections);
        lookupTimer->start();
    });
}

NetworkService::NetworkService(QObject *parent) : QObject(parent), worker(new NetworkWorker) {
    thread->setObjectName("Home Assistant WebSocket communications");
    worker->moveToThread(thread);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(worker, &NetworkWorker::listenFinished, this,
            [this](quint64 request, bool ok, quint16 port, QString message) {
                if (request != lifecycle)
                    return;
                starting = false;
                running = ok;
                error = message;
                emit listenFinished(request, ok, port, message);
            });
    connect(worker, &NetworkWorker::clientCount, this, &NetworkService::clientCount);
    connect(worker, &NetworkWorker::reconnectionsChanged, this, &NetworkService::reconnectionsChanged);
    connect(worker, &NetworkWorker::installationTransportFailed, this, &NetworkService::installationTransportFailed);
    connect(worker, &NetworkWorker::transmitted, this, &NetworkService::transmitted);
    connect(worker, &NetworkWorker::haCommunication, this, &NetworkService::haCommunication);
    connect(worker, &NetworkWorker::feedbackSupport, this, &NetworkService::feedbackSupport);
    connect(worker, &NetworkWorker::entityLookupResult, this, &NetworkService::entityLookupResult);
    connect(worker, &NetworkWorker::remoteState, this, &NetworkService::remoteState);
    connect(worker, &NetworkWorker::mqttState, this, &NetworkService::mqttState);
    connect(worker, &NetworkWorker::connectionProgress, this, &NetworkService::connectionProgress);
    connect(worker, &NetworkWorker::transportState, this, &NetworkService::transportState);
    connect(worker, &NetworkWorker::diagnostic, this, &NetworkService::diagnostic);
    connect(worker, &NetworkWorker::publishingStatsReady, this, [this](const QVariantMap &stats) {
        statsPending = false;
        emit publishingStatsReady(stats);
    });
    connect(worker, &NetworkWorker::desktopRoute, this, &NetworkService::desktopRoute);
    connect(worker, &NetworkWorker::desktopMessage, this, &NetworkService::desktopMessage);
    connect(worker, &NetworkWorker::commandRequested, this, &NetworkService::commandRequested);
    connect(worker, &NetworkWorker::commandSessionEnded, this, &NetworkService::commandSessionEnded);
    connect(worker, &NetworkWorker::installationState, this, &NetworkService::installationState);
    connect(worker, &NetworkWorker::installationEntityLookup, this, &NetworkService::installationEntityLookup);
    thread->start();
    QMetaObject::invokeMethod(worker, &NetworkWorker::initialize, Qt::QueuedConnection);
}

void NetworkWorker::changeDesktopPeer(WirePeer *peer) {
    if (desktopPeer == peer)
        return;
    if (desktopPeer && !desktopPeer->closed) {
        desktopPeer->setMaxAllowedIncomingFrameSize(32768);
        desktopPeer->setMaxAllowedIncomingMessageSize(32768);
    }
    desktopPeer = peer;
    desktopPending.clear();
    desktopCameras.clear();
    desktopCameraStreaming = false;
    desktopDashboardImport = false;
    desktopDashboard = {};
    desktopSubscription.clear();
    desktopRequestedSubscription.clear();
    desktopRouteId = peer ? QUuid::createUuid().toString(QUuid::Id128) : QString{};
    if (mqtt)
        mqtt->setDesktopFrames(peer && peer->mqtt);
    if (peer) {
        // Large replies (history and camera thumbnails) are allowed only on the
        // negotiated authenticated channel. Existing command limits still apply.
        peer->setMaxAllowedIncomingFrameSize(512 * 1024);
        peer->setMaxAllowedIncomingMessageSize(512 * 1024);
    }
    emit desktopRoute(installationId, desktopRouteId);
}

bool NetworkWorker::receiveDesktopMessage(WirePeer *peer, const QJsonObject &message) {
    const auto type = message["type"].toString();
    if (!type.startsWith("desktop_"))
        return false;
    if (!desktopPeers.contains(peer) || stopped)
        return true;
    if (type == "desktop_ready") {
        changeDesktopPeer(peer);
        desktopDashboardImport = message["dashboard_import"].toBool();
        if (!desktopDashboardImport && !desktopDashboard.id.isEmpty()) {
            desktopPending.remove(desktopDashboard.id);
            desktopDashboard = {};
        }
        desktopCameraStreaming = !peer->cloud && !peer->mqtt && message["camera_stream"].toBool();
        if (!desktopCameraStreaming) {
            for (const auto &id : desktopCameras.keys()) desktopPending.remove(id);
            desktopCameras.clear();
        }
        emit desktopMessage(installationId, desktopRouteId, {{"type", "desktop_ready"},
                            {"widget_templates", message["widget_templates"].toBool()},
                            {"dashboard_import", desktopDashboardImport},
                            {"camera_stream", desktopCameraStreaming},
                            {"web_url", message["web_url"].toString().left(2048)}});
        return true;
    }
    if (peer != desktopPeer || desktopRouteId.isEmpty())
        return true;
    const auto id = message["id"].toString();
    if (type == "desktop_camera") {
        auto camera = desktopCameras.find(id);
        auto deadline = desktopPending.find(id);
        const auto sequence = message["seq"].toInt();
        if (!desktopCameraStreaming || camera == desktopCameras.end() || deadline == desktopPending.end() ||
            deadline->hasExpired() || !camera->canReceive(sequence))
            return true;
        const auto image = message["image"].toString();
        if (!validCameraJpeg(image)) return true;
        camera->receive(sequence);
        deadline->setRemainingTime(DesktopCameraFlow::frameTimeout);
        emit desktopMessage(installationId, desktopRouteId,
                            {{"type", type}, {"id", id}, {"seq", sequence}, {"image", image}});
        return true;
    } else if (type == "desktop_states") {
        if (id.isEmpty() || id != desktopSubscription || message["rows"].toArray().size() > 128)
            return true;
    } else if (type == "desktop_result") {
        const auto it = desktopPending.find(id);
        if (it == desktopPending.end())
            return true;
        const bool expired = it.value().hasExpired();
        if (!id.isEmpty() && id == desktopDashboard.id) {
            QVariantMap result{{"type", type}, {"id", id}, {"ok", false}};
            if (!expired && desktopDashboardImport && message["ok"].toBool()) {
                QVariantMap data;
                const auto status = desktopDashboard.receive(message["data"].toObject(), data);
                if (status == DesktopDashboardRead::Status::Pending) return true;
                if (status == DesktopDashboardRead::Status::Complete) {
                    result.insert("ok", true);
                    result.insert("data", data);
                } else {
                    result.insert("code", "invalid_dashboard");
                    result.insert("message", "Home Assistant sent an invalid or oversized dashboard response.");
                }
            } else {
                result.insert("code", message["code"].toString().left(64));
                result.insert("message", message["message"].toString("Home Assistant could not read the dashboard.").left(1024));
            }
            desktopPending.erase(it);
            desktopDashboard = {};
            if (!expired) emit desktopMessage(installationId, desktopRouteId, result);
            return true;
        }
        desktopPending.erase(it);
        desktopCameras.remove(id);
        if (expired || !message["ok"].isBool())
            return true;
        if (id == desktopRequestedSubscription) {
            desktopRequestedSubscription.clear();
            if (message["ok"].toBool()) desktopSubscription = id;
        }
    } else {
        return true;
    }
    // Convert large catalogue pages and camera replies on the communications thread.
    emit desktopMessage(installationId, desktopRouteId, message.toVariantMap());
    return true;
}

void NetworkWorker::sendDesktopRequest(QString id, QString route, QJsonObject request) {
    // Never look up a route by entity ID or use another installation on failure.
    if (managedInstallations) {
        if (auto *child = installations.value(id))
            child->sendDesktopRequest(id, route, request);
        return;
    }
    if (id.isEmpty() || id != installationId || route.isEmpty() || route != desktopRouteId)
        return;
    const auto requestId = request["id"].toString();
    auto fail = [&](const QString &message, const QString &code = {}) {
        QVariantMap failure{{"type", "desktop_result"}, {"id", requestId}, {"ok", false}, {"message", message}};
        if (!code.isEmpty()) failure.insert("code", code);
        emit desktopMessage(id, route, failure);
    };
    const auto op = request["op"].toString();
    // Keep existing stream credits and subscriptions moving while command
    // leases rotate. A queued action still needs the current installation.
    const bool maintenance = op == "subscribe" || op == "camera_ack" || op == "cancel";
    if (stopped || control->identityGeneration.load() != appliedIdentity ||
        !installationAlive || (!installationAlive->load() && !(maintenance && desktopAlive && desktopAlive->load())) ||
        !desktopPeer ||
        desktopPeer->closed || !authenticated.contains(desktopPeer) || !isActiveInstallationPeer(desktopPeer)) {
        fail("Home Assistant disconnected before the request was sent.");
        return;
    }
    for (auto it = desktopPending.begin(); it != desktopPending.end();) {
        if (it.value().hasExpired()) {
            desktopCameras.remove(it.key());
            if (desktopDashboard.id == it.key()) desktopDashboard = {};
            it = desktopPending.erase(it);
        }
        else ++it;
    }
    const auto bytes = QJsonDocument(request).toJson(QJsonDocument::Compact);
    const auto target = request["target"].toString();
    if (bytes.size() > 64 * 1024) {
        fail("Home Assistant Desktop request limit reached.");
        return;
    }
    if (op == "camera_ack") {
        auto camera = desktopCameras.find(target);
        if (!desktopCameraStreaming || camera == desktopCameras.end() ||
            !camera->acknowledge(request["seq"].toInt()))
            return;
        // ACKs are one-way credit updates, never pending RPCs.
        desktopPeer->sendTextMessage(QString::fromUtf8(bytes), WirePeer::WriteKind::Acknowledgement);
        return;
    }
    if (op == "cancel") {
        desktopPending.remove(target);
        desktopCameras.remove(target);
        if (desktopDashboard.id == target) desktopDashboard = {};
        // Desktop has already retired this read. The peer may reply, but
        // nothing consumes the result. Leave the slot free for a replacement.
        desktopPeer->sendTextMessage(QString::fromUtf8(bytes));
        return;
    }
    if (op == "subscribe") desktopPending.remove(desktopRequestedSubscription);
    if (desktopPending.size() >= 64) {
        fail("Home Assistant Desktop request limit reached.", "busy");
        return;
    }
    if (DesktopDashboardRead::isRequest(op)) {
        if (!desktopDashboardImport) {
            fail("Dashboard imports are disabled for this connection.", "dashboard_unavailable");
            return;
        }
        if (requestId.isEmpty() || (op == "dashboard_get" && !DesktopDashboardRead::validPath(request["url_path"]))) {
            fail("Invalid dashboard request.", "invalid_dashboard");
            return;
        }
        if (!desktopDashboard.id.isEmpty()) {
            fail("A dashboard request is already in progress.", "busy");
            return;
        }
        desktopDashboard.id = requestId;
        desktopDashboard.listing = op == "dashboard_list";
    }
    if (op == "camera_open") {
        if (desktopCameras.size() >= DesktopCameraFlow::maxStreams) {
            fail("All live camera slots are in use.", "busy");
            return;
        }
        if (!desktopCameraStreaming || !DesktopCameraFlow::validRate(request["fps"].toInt())) {
            fail("Live video is unavailable for this connection.", "stream_unavailable");
            return;
        }
        desktopCameras.insert(requestId, DesktopCameraFlow{});
    }
    // Use the full request timeout for camera setup, including reader handoff.
    desktopPending.insert(requestId, QDeadlineTimer(20000));
    if (op == "subscribe")
        desktopRequestedSubscription = requestId;
    if (desktopPeer->sendTextMessage(QString::fromUtf8(bytes)) < 0 && desktopPending.remove(requestId)) {
        desktopCameras.remove(requestId);
        if (desktopDashboard.id == requestId) desktopDashboard = {};
        fail("Could not send the request to Home Assistant.");
    }
}

void NetworkService::sendDesktopRequest(QString installation, QString route, QJsonObject request) {
    QMetaObject::invokeMethod(worker, [target = worker, installation, route, request] {
        target->sendDesktopRequest(installation, route, request);
    });
}

QVariantMap NetworkWorker::publishingReport() {
    PublishingStats::Report summary;
    QVariantList homes;
    if (!managedInstallations)
        publishingStats.collect(publishClock.elapsed(), summary);
    auto ids = installations.keys();
    ids.sort();
    for (const auto &id : std::as_const(ids)) {
        auto *home = installations.value(id);
        const auto now = home->publishClock.elapsed();
        PublishingStats::Report detail;
        home->publishingStats.collect(now, detail);
        home->publishingStats.collect(now, summary);
        auto item = detail.toMap();
        item["id"] = id;
        item["name"] = home->installationOptions.value("name").toString();
        homes.append(item);
    }
    return {{"summary", summary.toMap()}, {"homes", homes}};
}

void NetworkService::requestPublishingStats() {
    if (statsPending)
        return;
    statsPending = true;
    QMetaObject::invokeMethod(worker, [target = worker] {
        emit target->publishingStatsReady(target->publishingReport());
    }, Qt::QueuedConnection);
}

void NetworkService::setEntityLookup(QString reading, QStringList keys) {
    QMetaObject::invokeMethod(worker, [target = worker, reading, keys] {
        target->setEntityLookup(reading, keys);
    });
}

NetworkService::~NetworkService() {
    revokeLeases();
    ++worker->control->generation;
    QMetaObject::invokeMethod(
        worker,
        [target = worker, t = thread] {
            target->stop();
            t->quit();
        },
        Qt::QueuedConnection);
    // Give the worker a moment to stop. If an OS or MQTT call is stuck, leave the
    // thread running; it deletes itself (and the worker) when it finishes.
    thread->wait(250);
}

void NetworkService::revokeLeases() {
    QMutexLocker lock(&worker->control->mutex);
    for (auto lease : worker->control->leases)
        *lease = false;
}

void NetworkService::listenAsync(QHostAddress address, quint16 port) {
    starting = true;
    const auto request = ++lifecycle;
    QMetaObject::invokeMethod(
        worker,
        [target = worker, address, port, request] {
            const bool ok = target->listen(address, port);
            emit target->listenFinished(request, ok, port, target->error);
        },
        Qt::QueuedConnection);
}

quint16 NetworkService::listen(QHostAddress address, quint16 port) {
    quint16 boundPort = 0;
    QMetaObject::invokeMethod(
        worker,
        [this, address, port, &boundPort] {
            running = worker->listen(address, port);
            error = worker->error;
            if (running)
                boundPort = worker->server->serverPort();
        },
        Qt::BlockingQueuedConnection);
    return boundPort;
}

void NetworkService::close() {
    ++lifecycle;
    revokeLeases();
    QMetaObject::invokeMethod(worker, &NetworkWorker::stop, Qt::QueuedConnection);
    running = false;
    starting = false;
}

void NetworkService::configure(QString device, QString token, QSslConfiguration ssl) {
    const auto generation = ++worker->control->identityGeneration;
    revokeLeases();
    QMetaObject::invokeMethod(
        worker,
        [=, target = worker] {
            target->configure(device, token, ssl);
            target->appliedIdentity = generation;
        },
        Qt::QueuedConnection);
}

void NetworkService::setInterval(int ms) {
    QMetaObject::invokeMethod(worker, [=, target = worker] { target->setInterval(ms); });
}

void NetworkService::setSnapshot(QJsonObject value) {
    enqueue(value, false);
}

std::shared_ptr<std::atomic_bool> NetworkWorker::commandLease(const QString &session) {
    for (const auto &client : commandClients)
        if (client.session == session)
            return client.alive;
    return {};
}

void NetworkWorker::replyCommand(const QString &session, const QString &id, bool ok, const QString &message,
                                 QJsonObject result) {
    for (auto *installation : installations)
        installation->replyCommand(session, id, ok, message, result);
    for (auto it = commandClients.begin(); it != commandClients.end(); ++it)
        if (it->session == session) {
            QJsonObject reply{
                {"type", "command_result"}, {"id", id}, {"ok", ok}, {"message", message.left(512)}};
            if (!result.isEmpty())
                reply["result"] = result;
            const bool mqttPeer = it.key()->mqtt; // Sending can abort and erase this iterator.
            const auto submitted = it.key()->sendTextMessage(
                QString::fromUtf8(QJsonDocument(reply).toJson(QJsonDocument::Compact)));
            if (mqttPeer)
                mqtt->recordResult(ok, submitted >= 0);
            return;
        }
}

std::shared_ptr<std::atomic_bool> NetworkService::commandLease(const QString &session) {
    if (!running)
        return {};
    QMutexLocker lock(&worker->control->mutex);
    if (worker->control->leaseIdentities.value(session) != worker->control->identityGeneration.load())
        return {};
    const auto installation = worker->control->installationLeases.value(session);
    if (installation && !installation->load())
        return {};
    return worker->control->leases.value(session);
}

void NetworkService::replyCommand(const QString &session, const QString &id, bool ok, const QString &message,
                                  QJsonObject result) {
    QMetaObject::invokeMethod(
        worker, [=, target = worker] { target->replyCommand(session, id, ok, message, result); });
}

void NetworkService::setEventSnapshot(QJsonObject value) {
    enqueue(value, true);
}

void NetworkService::replaceSnapshot(QJsonObject value) {
    {
        QMutexLocker lock(&mailbox->mutex);
        mailbox->values.clear();
        mailbox->queued = false;
        ++mailbox->ticket;
    }
    // Immediately suppress old-policy sends, then discard queued data on the worker.
    // The worker resumes only after the newest policy generation has been applied.
    const auto generation = ++worker->control->generation;
    QMetaObject::invokeMethod(
        worker,
        [target = worker, value, generation] {
            if (generation != target->control->generation.load())
                return;
            target->appliedGeneration = generation;
            target->replaceSnapshot(value);
        },
        Qt::QueuedConnection);
}

void NetworkService::enqueue(QJsonObject value, bool event) {
    QMutexLocker lock(&mailbox->mutex);
    auto &values = mailbox->values;
    // Coalesce only adjacent regular samples, never across an event boundary.
    if (!event && !values.isEmpty() && !values.back().event) {
        values.back().value = value;
        values.back().generation = worker->control->generation.load();
    } else {
        bool reset = values.size() >= 64;
        if (reset)
            values.clear();
        values.enqueue({value, event, reset, worker->control->generation.load()});
    }
    if (mailbox->queued)
        return;
    mailbox->queued = true;
    auto box = mailbox;
    auto target = worker;
    const auto ticket = ++mailbox->ticket;
    QMetaObject::invokeMethod(worker, [box, target, ticket] {
        QQueue<PendingSnapshot> batch;
        {
            QMutexLocker guard(&box->mutex);
            if (ticket != box->ticket)
                return;
            batch.swap(box->values);
            box->queued = false;
        }
        for (const auto &entry : batch) {
            if (entry.generation != target->control->generation.load())
                continue;
            if (entry.reset) {
                emit target->diagnostic(
                    "Producer queue exceeded limit; discarded backlog and resynchronised latest state");
                target->replaceSnapshot(entry.value);
            } else if (entry.event)
                target->eventSnapshot(entry.value);
            else
                target->setSnapshot(entry.value);
        }
    });
}

void NetworkWorker::retireRemoteSocket() {
    // A handshake can be aborted before it connects and never emit
    // disconnected. It must not occupy the new endpoint's connection slot.
    auto *socket = std::exchange(outbound, nullptr);
    if (!socket) return;
    socket->abort();
    // Connected sockets belong to WirePeer and follow its normal teardown.
    if (socket->parent() == this) socket->deleteLater();
}

void NetworkWorker::setRemote(QString url) {
    if (managedInstallations)
        return;
    remoteUrl = url;
    remoteDelay = 1000;
    remoteRetry->stop();
    retireRemoteSocket();
    emit connectionProgress("remote", "disabled");
    if (!stopped && !remoteUrl.isEmpty()) {
        remoteRetry->start(1000);
        emit connectionProgress("remote", "retrying", remoteRetry->interval());
    }
}

void NetworkWorker::connectRemote() {
    if (stopped || remoteUrl.isEmpty() || outbound)
        return;
    for (auto *peer : authenticated)
        if (!peer->mqtt || mqtt->preferred()) {
            emit remoteState("Existing connection active; remote standby");
            emit connectionProgress("remote", "standby");
            remoteRetry->start(5000);
            return;
        }
    const QUrl url(remoteUrl);
    if (url.scheme() != "wss" || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() ||
        url.hasFragment()) {
        emit diagnostic("Remote URL rejected");
        emit remoteState("Remote URL rejected; check the Home Assistant address");
        emit connectionProgress("remote", "failed");
        return;
    }
    auto *socket = prepareRemoteSocket();
    emit remoteState("Connecting securely to Home Assistant");
    emit connectionProgress("remote", "connecting");
    emit diagnostic("Connecting to configured Home Assistant remote endpoint");
    if (socket == outbound && !stopped) socket->open(url);
}

QWebSocket *NetworkWorker::prepareRemoteSocket() {
    auto *socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    outbound = socket;
    socket->setMaxAllowedIncomingFrameSize(32768);
    socket->setMaxAllowedIncomingMessageSize(32768);
    auto ssl = QSslConfiguration::defaultConfiguration();
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    ssl.setProtocol(QSsl::TlsV1_2OrLater);
    socket->setSslConfiguration(ssl);
    auto connected = std::make_shared<bool>(false);
    // A failed handshake can report both errorOccurred and disconnected. Only the
    // first one schedules the retry, so the backoff doubles once per failure.
    auto retryScheduled = std::make_shared<bool>(false);
    connect(socket, &QWebSocket::connected, this, [this, socket, connected] {
        if (socket != outbound || stopped || socket->requestUrl() != QUrl(remoteUrl)) {
            socket->abort();
            return;
        }
        *connected = true;
        attachSocket(socket);
        socket->sendTextMessage(QString::fromUtf8(QJsonDocument(QJsonObject{{"type", "remote_auth"},
                                                                            {"protocol", 2},
                                                                            {"device_id", device},
                                                                            {"token", token}})
                                                      .toJson(QJsonDocument::Compact)));
        emit diagnostic("Remote TLS connected; authenticating with Home Assistant");
        emit connectionProgress("remote", "authenticating");
    });
    connect(socket, &QWebSocket::disconnected, this, [this, socket, connected, retryScheduled] {
        if (outbound != socket) return;
        outbound = nullptr;
        const bool rejected = socket->closeCode() == QWebSocketProtocol::CloseCodePolicyViolated;
        const auto message = rejected
            ? QString("Home Assistant rejected remote authentication; check pairing and update the WHAT integration")
            : QString("Remote disconnected; reconnect scheduled");
        emit remoteState(message);
        if (rejected) emit diagnostic(message);
        if (!*connected)
            socket->deleteLater();
        if (std::exchange(*retryScheduled, true))
            return;
        if (!stopped && !remoteUrl.isEmpty()) {
            remoteRetry->start(remoteDelay + QRandomGenerator::global()->bounded(500));
            emit connectionProgress("remote", "retrying", remoteRetry->interval());
            remoteDelay = qMin(remoteDelay * 2, 60000);
        }
    });
    connect(socket, &QWebSocket::errorOccurred, this,
            [this, socket, retryScheduled](QAbstractSocket::SocketError error) {
        if (outbound != socket || stopped) return;
        // Extract only a status code: raw Qt errors can contain the private endpoint URL.
        const auto status = QRegularExpression("(?:status code|status):?\\s*([45][0-9]{2})",
                                               QRegularExpression::CaseInsensitiveOption)
                                .match(socket->errorString())
                                .captured(1);
        QString message;
        if (status == "404")
            message =
                "Remote HTTP 404: WHAT endpoint not found; install/update the WHAT Home Assistant integration and restart Home Assistant";
        else if (!status.isEmpty())
            message = "Remote HTTP " + status +
                      ": check Home Assistant remote access and reverse-proxy WebSocket settings";
        else if (error == QAbstractSocket::HostNotFoundError)
            message = "Remote hostname not found; check the cloud address and DNS";
        else if (error == QAbstractSocket::ConnectionRefusedError)
            message = "Remote connection refused; check Home Assistant remote access and port";
        else if (error == QAbstractSocket::SslHandshakeFailedError)
            message = "Remote TLS handshake failed; check certificate trust, expiry and the PC clock";
        else
            message = "Remote connection failed (network error " + QString::number(int(error)) +
                      "); check connectivity and Home Assistant remote access";
        emit diagnostic(message);
        emit remoteState(message);
        emit connectionProgress("remote", "failed");
        // Failed handshakes may never emit disconnected.
        if (socket == outbound && socket->state() == QAbstractSocket::UnconnectedState) {
            outbound = nullptr;
            socket->deleteLater();
            if (!std::exchange(*retryScheduled, true) && !stopped && !remoteUrl.isEmpty()) {
                remoteRetry->start(remoteDelay);
                emit connectionProgress("remote", "retrying", remoteRetry->interval());
                remoteDelay = qMin(remoteDelay * 2, 60000);
            }
        }
    });
    QTimer::singleShot(15000, socket, [this, socket] {
        if (outbound != socket) return;
        bool found = false;
        for (auto *peer : authenticated)
            if (peer->socket == socket)
                found = true;
        if (!found)
            socket->abort();
    });
    return socket;
}

void NetworkService::setRemote(QString url) {
    QMetaObject::invokeMethod(worker, [target = worker, url] { target->setRemote(url); });
}

void NetworkWorker::setMqtt(QJsonObject options) {
    if (managedInstallations)
        return;
    const bool onlyPreference = (options.keys() == mqttOptions.keys());
    auto a = options, b = mqttOptions;
    a.remove("preferred");
    b.remove("preferred");
    mqttOptions = options;
    if (!stopped) {
        if (onlyPreference && a == b)
            mqtt->setPreferred(options["preferred"].toBool());
        else
            mqtt->configure(options, device, token);
    }
}

void NetworkService::setMqtt(QJsonObject options) {
    QMetaObject::invokeMethod(worker, [target = worker, options] { target->setMqtt(options); });
}

void NetworkWorker::setDiagnostics(bool enabled) {
#ifndef QT_NO_DEBUG
    enabled = true;
#endif
    diagnosticsEnabled = enabled;
    for (auto *installation : installations)
        installation->setDiagnostics(enabled);
    mqtt->setDiagnostics(enabled);
    if (enabled)
        updateTransportState();
}

void NetworkService::setDiagnostics(bool enabled) {
    QMetaObject::invokeMethod(worker, [target = worker, enabled] { target->setDiagnostics(enabled); });
}
