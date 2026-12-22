#pragma once
#include <QByteArrayView>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <functional>

namespace MonitorDdc {
// Blocking calls for the monitor worker. No native handles or device paths leave this module.
QJsonObject scan(const QJsonObject &topology, bool refresh = false,
                 const std::function<bool()> &cancelled = {});
QString write(const QJsonObject &topology, const QString &id, const QString &feature, int value,
              const std::function<bool()> &cancelled, QJsonObject &result);

namespace detail {
QJsonArray parseInputs(QByteArrayView capabilities);
QMap<QString, QString> uniqueSources(const QJsonObject &expected, const QJsonArray &active,
                                     const QMap<QString, QString> &names);

// The same validation, scaling and readback path is exercised with simulated VCP replies.
struct Reading {
    int value = -1;
    int maximum = 0;
};

struct Device {
    std::function<Reading(int)> read;
    std::function<bool(int, int)> set;
    std::function<QJsonArray()> inputs;
};

QString apply(const Device &device, const QString &feature, int value, const std::function<bool()> &cancelled,
              QJsonObject &result);
} // namespace detail
} // namespace MonitorDdc
