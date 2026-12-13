#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QElapsedTimer>
#include <QDateTime>
#include <QNetworkInterface>
#include <functional>
#include <optional>

struct _MIB_IF_ROW2;

// Used by one background worker at a time. Never touches the GUI or HWiNFO.
class WindowsCollector {
public:
    QJsonArray collect(const QJsonObject &options, const QJsonArray &configuredVolumes = {});
    QSet<QString> restoreVolumes(const QJsonArray &catalog);
    QString wifiIssue() const { return wifiAccessIssue; }
    bool networkSnapshotComplete() const { return haveNetworkSnapshot; }

private:
    friend class ControllerTests;
    static QString bootTimestamp(const QDateTime &now, quint64 uptimeMs) {
        return now.addMSecs(-qint64(uptimeMs)).toUTC().toString(Qt::ISODate);
    }
    static QString networkAdapterId(const _MIB_IF_ROW2 &row);
    bool haveNetworkSnapshot = false;
    std::function<QList<QNetworkInterface>()> networkInterfaces = QNetworkInterface::allInterfaces;
    QMap<QString, QJsonObject> volumes;
    QJsonArray disconnectedVolumes(const QSet<QString> &present, const QSet<QString> &configured, qint64 now);
    struct NetworkSample {
        quint64 received = 0, sent = 0;
        qint64 timestamp = 0;
        bool up = false;
    };
    QMap<QString, NetworkSample> networkSamples;
    std::optional<QPair<double, double>> networkRates(const QString &id, const NetworkSample &sample);
    QElapsedTimer networkClock, slowClock, bridgeClock;
    QJsonArray slowRows, bridgeRows, securityRows;
    QString wifiAccessIssue;
};
