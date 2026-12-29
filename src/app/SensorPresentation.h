#pragma once
#include <QVariantMap>

namespace SensorPresentation {
inline bool temperatureUnit(const QString &unit) {
    return unit == QString::fromUtf8("°C") || unit == QString::fromUtf8("°F") ||
           unit == "C" || unit == "F" || unit == "K";
}

// Windows reports both timeline values in seconds. Keep the historical
// unitless wire metadata stable for HA and label only copies used by the UI.
inline bool needsMediaSeconds(const QString &id, const QVariantMap &reading) {
    return (id == "win_media_position" || id == "win_media_duration") &&
           reading.value("source") == "windows" && reading.value("kind") == "number" &&
           reading.value("unit").toString().isEmpty();
}

inline QString unit(const QVariantMap &reading) {
    auto symbol = reading.value("unit").toString();
    if (symbol == "C" || symbol == "F")
        symbol.prepend(QChar(0x00b0));
    else if (symbol.isEmpty() && needsMediaSeconds(reading.value("id").toString(), reading))
        symbol = QStringLiteral("s");
    return symbol;
}
} // namespace SensorPresentation
