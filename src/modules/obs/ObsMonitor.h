#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QWebSocket>

// Local OBS WebSocket v5. One read-only batch in flight at a time.
class ObsMonitor final : public QObject {
    Q_OBJECT
public:
    explicit ObsMonitor(QObject *parent = nullptr);
    void configure(bool enabled, int port, const QByteArray &password, int pollMs);
    void setPollInterval(int milliseconds);
    static QJsonArray readings(const QJsonObject &responses, bool connected);
signals:
    void sample(bool connected, const QString &status, const QJsonArray &rows);
private:
    void connectLocal();
    void resetSocket();
    void offline(const QString &message, bool retry = true);
    void receive(const QString &message);
    void request();
    void send(int op, const QJsonObject &data);
    QWebSocket *socket = nullptr;
    QTimer next, timeout;
    enum class Phase { Idle, Hello, Identify, Ready } phase = Phase::Idle;
    bool active = false;
    int port = 4455, interval = 2000, backoff = 2000;
    quint64 serial = 0;
    QString pending;
    QByteArray password;
};
