#pragma once

#include <QElapsedTimer>
#include <QSet>
#include <QTcpServer>
#include <memory>
#include <optional>

struct FluxSample {
    int kelvin = 0;
    double brightness = 0;
    std::optional<double> unitFade;
    std::optional<int> hueKelvin;
};
Q_DECLARE_METATYPE(FluxSample)

class FluxReceiver final : public QObject {
    Q_OBJECT
public:
    explicit FluxReceiver(QObject *parent = nullptr);
    ~FluxReceiver() override;

    QString start(quint16 port);
    void stop();
    bool isListening() const;
    QString url() const;

signals:
    void sampleReceived(FluxSample sample);

private:
    void acceptClient();
    bool admitRequest();

    std::unique_ptr<QTcpServer> server_;
    QSet<QTcpSocket *> clients_;
    QElapsedTimer requestWindow_;
    int requests_ = 0;
};
