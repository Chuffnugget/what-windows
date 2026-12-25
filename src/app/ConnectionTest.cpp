#include "Controller.h"
#include "InstallationConfig.h"
#include "comms/MqttBridge.h"
#include "modules/haweb/WebOptions.h"
#include <QEventLoop>
#include <QFutureWatcher>
#include <QNetworkProxy>
#include <QSslSocket>
#include <QTcpSocket>
#include <QUuid>
#include <QtConcurrentRun>

namespace {
struct Result {
    bool ok;
    QString text;
};

Result checkLan(int port, const QString &fingerprint) {
    if (port < 1024 || port > 65535) return {false, "Enter a port between 1024 and 65535."};
    if (fingerprint.isEmpty()) {
        // Match the listener's wildcard bind without accepting connections,
        // touching the current listener or changing the configured port.
        QTcpSocket probe;
        probe.setProxy(QNetworkProxy::NoProxy);
        if (!probe.bind(QHostAddress::Any, quint16(port), QAbstractSocket::DontShareAddress))
            return {false, QString("Port %1 is in use or unavailable on this PC.").arg(port)};
        return {true, QString("Port %1 is available on this PC. Only port availability was checked.").arg(port)};
    }
    QSslSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    // Only the loopback connection uses the PC's pinned self-signed identity.
    socket.setPeerVerifyMode(QSslSocket::QueryPeer);
    socket.connectToHostEncrypted("127.0.0.1", quint16(port));
    if (!socket.waitForEncrypted(5000))
        return {false, QString("Could not reach the WHAT API on port %1 on this PC.").arg(port)};
    const auto digest = socket.peerCertificate().digest(QCryptographicHash::Sha256).toHex(':');
    if (digest.isEmpty() || QString::fromLatin1(digest) != fingerprint)
        return {false, QString("The certificate on port %1 does not match this PC.").arg(port)};
    return {true, QString("WHAT API responded on port %1 on this PC. Pairing and firewall access are unverified.").arg(port)};
}

// Each check owns its sockets, timer and event loop in a worker thread.
// No interaction with live sessions, pairing tokens or persisted settings.
Result checkHomeAssistant(QUrl url) {
    QEventLoop loop;
    QWebSocket socket;
    socket.setMaxAllowedIncomingFrameSize(32768);
    socket.setMaxAllowedIncomingMessageSize(32768);
    auto ssl = socket.sslConfiguration();
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    ssl.setProtocol(QSsl::TlsV1_2OrLater);
    socket.setSslConfiguration(ssl);
    Result result = {false, "Connection timed out. Check the address or try again later."};
    QObject::connect(&socket, &QWebSocket::textMessageReceived, &loop, [&](const QString &text) {
        const auto greeting = QJsonDocument::fromJson(text.toUtf8());
        const bool ha = greeting.isObject() && greeting.object()["type"] == "auth_required";
        result = {ha, ha ? "Home Assistant responded. Sign-in and WHAT pairing were not tested."
                         : "This address did not return a Home Assistant login prompt."};
        loop.quit();
    });
    QObject::connect(&socket, &QWebSocket::errorOccurred, &loop, [&](QAbstractSocket::SocketError code) {
        result = {false, code == QAbstractSocket::SslHandshakeFailedError
            ? "TLS verification failed. Check the server name and certificate."
            : "Could not reach Home Assistant. Check the address and try again."};
        loop.quit();
    });
    url.setScheme(url.scheme() == "https" ? "wss" : "ws");
    // The normal HA endpoint identifies itself before credentials are sent.
    // Opening WHAT's pairing endpoint without authenticating counts as a failure.
    url.setPath("/api/websocket");
    QTimer::singleShot(8000, &loop, &QEventLoop::quit);
    QTimer::singleShot(0, &loop, [&] { socket.open(url); });
    loop.exec();
    QObject::disconnect(&socket, nullptr, &loop, nullptr);
    if (socket.state() == QAbstractSocket::ConnectedState) socket.close();
    else socket.abort();
    return result;
}

Result checkMqtt(QJsonObject options) {
    QEventLoop loop;
    MqttBridge broker;
    Result result = {false, "Broker timed out. Check the host, port and TLS settings."};
    QObject::connect(&broker, &MqttBridge::progress, &loop, [&](const QString &phase) {
        if (phase == "accepted")
            result = {true, "Broker accepted the connection. No topics were subscribed to or published."};
        else if (phase == "denied")
            result = {false, "Broker refused access. Check the username, password and broker permissions."};
        else if (phase == "failed" || phase == "retrying")
            result = {false, "Could not connect. Check the broker, credentials, TLS and certificate files."};
        else return;
        loop.quit();
    });
    QTimer::singleShot(11000, &loop, &QEventLoop::quit);
    QTimer::singleShot(0, &loop, [&] { broker.testBroker(options); });
    loop.exec();
    return result;
}
} // namespace

bool Controller::canReuseBrokerPassword(const QVariantMap &home, const QVariantMap &mqtt) const {
    // Test and Save must agree when a user changes the CA or client certificate.
    return home.value("hasPassword").toBool() && InstallationConfig::sameBrokerAccount(
        QJsonObject::fromVariantMap(home.value("mqtt").toMap()), QJsonObject::fromVariantMap(mqtt));
}

QString Controller::testConnection(const QString &route, const QVariantMap &values,
                                   const QString &password, bool clearPassword) {
    if (pendingConnectionTests >= 4) return {};
    const auto request = QUuid::createUuid().toString(QUuid::Id128);
    const int port = values.value("port", configuredPort()).toInt();
    const auto pin = server.isListening() && port == activePort ? fingerprint : QString{};
    const bool mqtt = route == "mqtt";
    const auto address = values.value("url").toString().trimmed();
    auto options = QJsonObject::fromVariantMap(values.value("mqtt").toMap());
    QByteArray savedPassword;
    if (mqtt && !clearPassword && password.isEmpty()) {
        const auto id = values.value("id").toString();
        for (const auto &row : installationConfiguration()) {
            const auto home = row.toMap();
            if (home.value("id").toString() != id || id.isEmpty()) continue;
            if (canReuseBrokerPassword(home, values.value("mqtt").toMap()))
                savedPassword = settings.value(InstallationConfig::credentialKey(id)).toMap().value("password").toByteArray();
            break;
        }
    }

    auto *watcher = new QFutureWatcher<Result>(this);
    ++pendingConnectionTests;
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, request] {
        --pendingConnectionTests;
        const auto result = watcher->result();
        watcher->deleteLater();
        emit connectionTestFinished(request, result.ok, result.text);
    });
    watcher->setFuture(QtConcurrent::run([=]() mutable -> Result {
        if (route == "lan") return checkLan(port, pin);
        if (route == "web" || route == "webCloud") {
            const auto origin = WebOptions::origin(address);
            if (route == "webCloud" && QUrl(origin).scheme() != "https")
                return {false, "Enter a valid HTTPS address for the cloud fallback."};
            if (origin.isEmpty()) return {false, "Enter a valid Home Assistant dashboard address."};
            return checkHomeAssistant(QUrl(origin));
        }
        if (!mqtt && route != "cloud") return {false, "Unknown connection type."};
        // Validate just this route, even if the rest of the form is incomplete.
        QJsonObject definition = {{"id", request}, {"name", "Test"}, {"enabled", true}, {"controls", false},
            {"type", mqtt ? "mqtt" : "api"}, {"allowLan", mqtt}, {"url", mqtt ? QString{} : address},
            {"mqtt", mqtt ? options : QJsonObject{}}};
        const auto issue = InstallationConfig::validate(definition);
        if (!issue.isEmpty()) return {false, issue};
        if (!mqtt) return checkHomeAssistant(QUrl(address));
        const auto passwordIssue = InstallationConfig::validateBrokerPassword(password, clearPassword);
        if (!passwordIssue.isEmpty()) return {false, passwordIssue};
        try {
            options["password"] = savedPassword.isEmpty() ? password : QString::fromUtf8(unprotectSecret(savedPassword));
        } catch (const std::exception &) {
            return {false, "Re-enter your broker password to test this connection."};
        }
        return checkMqtt(options);
    }));
    return request;
}
