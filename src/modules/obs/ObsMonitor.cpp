#include "ObsMonitor.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <cmath>

namespace {
const QStringList requests{"GetStats","GetStreamStatus","GetRecordStatus","GetCurrentProgramScene",
                           "GetVirtualCamStatus","GetReplayBufferStatus","GetStudioModeEnabled","GetVersion"};
QByteArray digest(const QByteArray &bytes) {
    return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toBase64();
}
}

ObsMonitor::ObsMonitor(QObject *parent) : QObject(parent) {
    next.setSingleShot(true);
    timeout.setSingleShot(true);
    connect(&next, &QTimer::timeout, this, [this] {
        if (phase == Phase::Ready) request();
        else connectLocal();
    });
    connect(&timeout, &QTimer::timeout, this, [this] { offline("OBS did not respond. Retrying…"); });
}

void ObsMonitor::configure(bool enabled, int newPort, const QByteArray &secret, int pollMs) {
    resetSocket();
    active = enabled;
    port = qBound(1, newPort, 65535);
    setPollInterval(pollMs);
    password = active ? secret : QByteArray{};
    backoff = 2000;
    if (active) {
        emit sample(false, "Connecting to OBS…", readings({},false));
        connectLocal();
    }
}

void ObsMonitor::setPollInterval(int milliseconds) {
    interval = qBound(500, milliseconds, 60000);
    // Do not restart a retry, abandon a batch or reconnect to change the cadence.
    if (phase == Phase::Ready && next.isActive())
        next.start(interval);
}

void ObsMonitor::resetSocket() {
    next.stop();
    timeout.stop();
    phase = Phase::Idle;
    pending.clear();
    if (!socket) return;
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();
    socket = nullptr;
}

void ObsMonitor::offline(const QString &message, bool retry) {
    resetSocket();
    if (!active) return;
    if (retry) {
        next.start(backoff);
        backoff = qMin(30000, backoff * 2);
    }
    emit sample(false, message, readings({},false));
}

void ObsMonitor::connectLocal() {
    if (!active || socket) return;
    socket = new QWebSocket(QString{}, QWebSocketProtocol::VersionLatest, this);
    socket->setProxy(QNetworkProxy::NoProxy);
    socket->setMaxAllowedIncomingFrameSize(256 * 1024);
    socket->setMaxAllowedIncomingMessageSize(256 * 1024);
    connect(socket, &QWebSocket::textMessageReceived, this, &ObsMonitor::receive);
    connect(socket, &QWebSocket::errorOccurred, this, [this] {
        offline("Open OBS and enable its WebSocket server. Retrying…");
    });
    connect(socket, &QWebSocket::disconnected, this, [this] {
        if (int(socket->closeCode()) == 4009)
            offline("OBS rejected the password. Update it and reconnect.", false);
        else offline("OBS disconnected. Retrying…");
    });
    phase = Phase::Hello;
    timeout.start(8000);
    socket->open(QUrl(QString("ws://127.0.0.1:%1").arg(port)));
}

void ObsMonitor::send(int op, const QJsonObject &data) {
    const auto message = QJsonDocument(QJsonObject{{"op",op},{"d",data}}).toJson(QJsonDocument::Compact);
    socket->sendTextMessage(QString::fromUtf8(message));
}

void ObsMonitor::request() {
    if (!socket || phase != Phase::Ready || !pending.isEmpty()) return;
    QJsonArray batch;
    for (const auto &name : requests) batch.append(QJsonObject{{"requestType", name}});
    pending = QString::number(++serial);
    timeout.start(8000);
    send(8, {{"requestId",pending},{"haltOnFailure",false},{"executionType",0},{"requests",batch}});
}

void ObsMonitor::receive(const QString &message) {
    const auto envelope = QJsonDocument::fromJson(message.toUtf8()).object();
    const auto op = envelope["op"].toInt(-1);
    const auto body = envelope["d"].toObject();
    if (phase == Phase::Hello && op == 0) {
        if (body["rpcVersion"].toInt() < 1) {
            offline("OBS WebSocket 5 or newer is required.",false);
            return;
        }
        QJsonObject identify{{"rpcVersion",1},{"eventSubscriptions",0}};
        if (body.contains("authentication")) {
            const auto auth = body["authentication"].toObject();
            const auto salt = auth["salt"].toString().toUtf8();
            const auto challenge = auth["challenge"].toString().toUtf8();
            if (password.isEmpty() || salt.isEmpty() || challenge.isEmpty() || salt.size()>1024 || challenge.size()>1024) {
                offline("Enter the password from OBS WebSocket Server Settings.",false);
                return;
            }
            identify["authentication"] = QString::fromLatin1(digest(digest(password + salt) + challenge));
        }
        phase = Phase::Identify;
        send(1, identify);
    } else if (phase == Phase::Identify && op == 2 && body["negotiatedRpcVersion"].toInt() == 1) {
        phase = Phase::Ready;
        request();
    } else if (phase == Phase::Ready && op == 9 && !pending.isEmpty() && body["requestId"] == pending) {
        QJsonObject data;
        for (auto item : body["results"].toArray()) {
            const auto response = item.toObject();
            const auto type = response["requestType"].toString();
            if (requests.contains(type) && response["requestStatus"].toObject()["result"].toBool()
                    && response["responseData"].isObject())
                data[type] = response["responseData"];
        }
        if (data.isEmpty()) {
            offline("OBS returned no status readings. Retrying…");
            return;
        }
        timeout.stop();
        pending.clear();
        backoff = 2000;
        next.start(interval);
        emit sample(true, "Connected to OBS", readings(data,true));
    }
}

QJsonArray ObsMonitor::readings(const QJsonObject &responses, bool connected) {
    QJsonArray rows;
    auto add = [&](QString id, QString group, QString label, QString kind, QJsonValue value, QString unit = {}) {
        const bool valid = kind == "binary" ? value.isBool() :
                           kind == "text" ? value.isString() && !value.toString().isEmpty() :
                           value.isDouble() && std::isfinite(value.toDouble()) && value.toDouble() >= 0;
        if (!valid) value = QJsonValue::Null;
        if (value.isString()) value = value.toString().left(240);
        rows.append(QJsonObject{{"id","obs_"+id},{"source","obs"},{"group",group},{"name",label},
                                {"kind",kind},{"value",value},{"available",valid},{"recommended",false},
                                {"unit",unit},{"type",0},{"state_class",kind == "number" ? "measurement" : ""}});
    };
    const auto values = connected ? responses : QJsonObject{};
    add("connected","Session","Connected","binary",connected);
    add("version","Session","OBS version","text",values["GetVersion"].toObject()["obsVersion"]);
    add("scene","Session","Current scene","text",values["GetCurrentProgramScene"].toObject()["currentProgramSceneName"]);
    add("studio","Session","Studio mode","binary",values["GetStudioModeEnabled"].toObject()["studioModeEnabled"]);
    add("virtual_camera","Session","Virtual camera active","binary",values["GetVirtualCamStatus"].toObject()["outputActive"]);
    add("replay_buffer","Session","Replay buffer active","binary",values["GetReplayBufferStatus"].toObject()["outputActive"]);
    for (bool stream : {true,false}) {
        const QString prefix = stream ? "stream_" : "record_";
        const QString group = stream ? "Streaming" : "Recording";
        const auto state = values[stream ? "GetStreamStatus" : "GetRecordStatus"].toObject();
        add(prefix+"active",group,"Active","binary",state["outputActive"]);
        add(prefix+"duration",group,"Duration","number",state["outputDuration"].isDouble()
            ? QJsonValue(state["outputDuration"].toDouble()/1000.0) : QJsonValue::Null,"s");
        add(prefix+"bytes",group,"Output size","number",state["outputBytes"],"B");
        if (stream) {
            add("stream_reconnecting",group,"Reconnecting","binary",state["outputReconnecting"]);
            add("stream_skipped",group,"Skipped frames","number",state["outputSkippedFrames"]);
            add("stream_total",group,"Total frames","number",state["outputTotalFrames"]);
            add("stream_congestion",group,"Congestion","number",state["outputCongestion"].isDouble()
                ? QJsonValue(state["outputCongestion"].toDouble()*100) : QJsonValue::Null,"%");
        } else add("record_paused",group,"Paused","binary",state["outputPaused"]);
    }
    const auto stats = values["GetStats"].toObject();
    add("fps","Performance","Frame rate","number",stats["activeFps"],"fps");
    add("render_ms","Performance","Average frame render time","number",stats["averageFrameRenderTime"],"ms");
    add("render_skipped","Performance","Skipped rendering frames","number",stats["renderSkippedFrames"]);
    add("encoding_skipped","Performance","Skipped encoding frames","number",stats["outputSkippedFrames"]);
    add("cpu","Performance","CPU usage","number",stats["cpuUsage"],"%");
    add("memory","Performance","Memory usage","number",stats["memoryUsage"],"MB");
    add("disk","Performance","Available disk space","number",stats["availableDiskSpace"],"MB");
    return rows;
}
