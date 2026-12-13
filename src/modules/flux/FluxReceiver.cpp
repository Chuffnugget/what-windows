#include "FluxReceiver.h"

#include <QNetworkProxy>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimer>

namespace {
constexpr int maxClients = 8;
constexpr int maxRequestBytes = 8192;
constexpr int maxRequestsPerSecond = 32;

void respond(QTcpSocket *socket, const char *status) {
    socket->write(QByteArray("HTTP/1.1 ") + status + "\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
    socket->disconnectFromHost();
}

struct FluxPost {
    FluxSample sample;
    qsizetype bodyBytes = 0;
};

// Windows f.lux 4.150 sends four query fields and a single NUL byte.
const char *parseHeaders(QByteArrayView headers, quint16 port, FluxPost &post) {
    if (headers.count('\n') > 64)
        return "400 Bad Request";
    const auto lines = QString::fromLatin1(headers).split("\r\n");
    const auto start = lines.front().split(' ');
    if (start.size() != 3 || (start[2] != "HTTP/1.1" && start[2] != "HTTP/1.0"))
        return "400 Bad Request";
    if (start[0] != "POST")
        return "405 Method Not Allowed";
    if (!start[1].startsWith("/flux?"))
        return "404 Not Found";

    static const QRegularExpression header(R"(\A([a-zA-Z0-9!#$%&'*+.^_\x60|~-]+):([\t\x20-\x7e\x80-\xff]*)\z)");
    bool hasHost = false;
    bool hasLength = false;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const auto match = header.match(lines[i]);
        if (!match.hasMatch())
            return "400 Bad Request";
        const auto name = match.captured(1).toLower();
        const auto value = match.capturedView(2).trimmed();
        // A web page must not be able to create sensor updates via a form or fetch.
        if (name == "origin" || name == "referer" || name.startsWith("sec-fetch-"))
            return "403 Forbidden";
        if (name == "host") {
            const auto host = value.toString().toLower();
            const auto suffix = ":" + QString::number(port);
            if (hasHost || (host != "127.0.0.1" + suffix && host != "localhost" + suffix))
                return "403 Forbidden";
            hasHost = true;
        } else if (name == "content-length") {
            if (hasLength || (value != u"0" && value != u"1"))
                return "400 Bad Request";
            post.bodyBytes = value == u"1" ? 1 : 0;
            hasLength = true;
        } else if (name == "transfer-encoding" || name == "expect") {
            return "400 Bad Request";
        }
    }
    if (!hasHost && start[2] == "HTTP/1.1")
        return "400 Bad Request";

    const auto fields = start[1].sliced(6).split('&');
    if (fields.size() < 2 || fields.size() > 16)
        return "400 Bad Request";
    static const QRegularExpression fieldPattern(R"(\A([a-z][a-z0-9_]{0,31})=([0-9]{1,8}(?:\.[0-9]{1,12})?)\z)");
    static const QRegularExpression temperature(R"(\A[1-9][0-9]{0,7}\z)");
    static const QRegularExpression ratio(R"(\A(?:0(?:\.[0-9]+)?|1(?:\.0+)?)\z)");
    QSet<QString> seen;
    for (const auto &field : fields) {
        const auto match = fieldPattern.match(field);
        if (!match.hasMatch())
            return "400 Bad Request";
        const auto key = match.captured(1);
        if (seen.contains(key))
            return "400 Bad Request";
        seen.insert(key);
        const auto value = match.captured(2);
        if (key == "ct" || key == "huect") {
            if (!temperature.match(value).hasMatch())
                return "400 Bad Request";
            const int kelvin = value.toInt();
            if (key == "ct") {
                // f.lux 4.150 clamps each schedule target to this range.
                if (kelvin < 800 || kelvin > 100000)
                    return "400 Bad Request";
                post.sample.kelvin = kelvin;
            } else {
                // Hue uses a separate reciprocal-temperature offset and can fall below 800 K.
                post.sample.hueKelvin = kelvin;
            }
        } else if (key == "bri" || key == "unitfade") {
            if (!ratio.match(value).hasMatch())
                return "400 Bad Request";
            if (key == "bri")
                post.sample.brightness = value.toDouble();
            else
                post.sample.unitFade = value.toDouble();
        }
        // Ignore new numeric fields so future f.lux versions can extend the feed.
    }
    if (!seen.contains("ct") || !seen.contains("bri"))
        return "400 Bad Request";
    return nullptr;
}
} // namespace

FluxReceiver::FluxReceiver(QObject *parent) : QObject(parent) {}

FluxReceiver::~FluxReceiver() {
    stop();
}

QString FluxReceiver::start(quint16 port) {
    if (server_ && port == server_->serverPort())
        return {};
    auto candidate = std::make_unique<QTcpServer>();
    candidate->setProxy(QNetworkProxy::NoProxy);
    candidate->setMaxPendingConnections(maxClients);
    candidate->setListenBacklogSize(maxClients);
    if (!candidate->listen(QHostAddress::LocalHost, port))
        return candidate->errorString();
    stop();
    server_ = std::move(candidate);
    connect(server_.get(), &QTcpServer::pendingConnectionAvailable, this, &FluxReceiver::acceptClient);
    return {};
}

void FluxReceiver::stop() {
    server_.reset();
    const auto clients = clients_;
    for (auto *socket : clients)
        socket->abort();
    clients_.clear();
    requestWindow_.invalidate();
    requests_ = 0;
}

bool FluxReceiver::isListening() const {
    return server_ != nullptr;
}

QString FluxReceiver::url() const {
    return isListening() ? QStringLiteral("http://127.0.0.1:%1/flux").arg(server_->serverPort()) : QString();
}

void FluxReceiver::acceptClient() {
    auto *socket = server_->nextPendingConnection();
    if (!socket)
        return;
    socket->setParent(this);
    if (!socket->peerAddress().isLoopback() || clients_.size() >= maxClients) {
        socket->abort();
        socket->deleteLater();
        return;
    }
    clients_.insert(socket);
    socket->setReadBufferSize(maxRequestBytes + 1);
    connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
        clients_.remove(socket);
        socket->deleteLater();
    });
    QTimer::singleShot(3000, socket, &QTcpSocket::abort);
    connect(socket, &QTcpSocket::readyRead, this,
            [this, socket, request = QByteArray(), post = FluxPost{}, expected = qsizetype(0)]() mutable {
        if (socket->state() != QAbstractSocket::ConnectedState)
            return;
        const auto offset = qMax<qsizetype>(0, request.size() - 3);
        request.append(socket->readAll());
        if (request.size() > maxRequestBytes) {
            respond(socket, "431 Request Header Fields Too Large");
            return;
        }
        if (!expected) {
            const auto end = request.indexOf("\r\n\r\n", offset);
            if (end < 0)
                return;
            if (!admitRequest()) {
                respond(socket, "429 Too Many Requests");
                return;
            }
            if (const auto *error = parseHeaders(QByteArrayView(request).first(end), socket->localPort(), post)) {
                respond(socket, error);
                return;
            }
            expected = end + 4 + post.bodyBytes;
        }
        if (request.size() < expected)
            return;
        if (request.size() != expected || (post.bodyBytes == 1 && request.back() != '\0')) {
            respond(socket, "400 Bad Request");
            return;
        }
        respond(socket, "200 OK");
        emit sampleReceived(post.sample);
    });
}

bool FluxReceiver::admitRequest() {
    if (!requestWindow_.isValid() || requestWindow_.elapsed() >= 1000) {
        requestWindow_.start();
        requests_ = 0;
    }
    if (requests_ >= maxRequestsPerSecond)
        return false;
    ++requests_;
    return true;
}
