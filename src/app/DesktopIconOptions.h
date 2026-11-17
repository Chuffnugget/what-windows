#pragma once
#include <QVariantList>
#include <QVariantMap>
#include <QUuid>

// Desktop activation is independent of the sensor/image used for its artwork.
// Persist a small action allowlist; configuration never contains executable code.
namespace DesktopIconOptions {
inline QVariantList actions() {
    return {QVariantMap{{"id", "front"}, {"name", "Bring Desktop to Front"}},
            QVariantMap{{"id", "toggle"}, {"name", "Show / Hide Desktop"}},
            QVariantMap{{"id", "minimise"}, {"name", "Minimise Desktop"}},
            QVariantMap{{"id", "edit"}, {"name", "Edit Desktop Layout"}},
            QVariantMap{{"id", "close"}, {"name", "Close Desktop"}}};
}
inline bool validAction(const QString &action) {
    return action == "front" || action == "toggle" || action == "minimise" || action == "edit" || action == "close";
}
inline bool isDesktop(const QVariantMap &entry) {
    return entry["id"] != "main" && entry["target"] == "desktop";
}
inline QString action(const QVariantMap &entry) {
    const auto value = entry["action"].toString();
    return validAction(value) ? value : QStringLiteral("front");
}
inline QString description(const QVariantMap &entry) {
    for (const auto &value : actions())
        if (value.toMap()["id"] == action(entry)) return value.toMap()["name"].toString();
    return {};
}
inline void read(QVariantMap &clean, const QVariantMap &saved) {
    if (!isDesktop(saved)) return;
    clean["target"] = "desktop";
    clean["action"] = action(saved);
    clean["sensor"] = saved["sensor"].toString().left(512);
    clean["symbol"] = clean["sensor"].toString().isEmpty() && saved["image"].toString().isEmpty() ? "grid" : "";
    if (saved["image"].toString().size() <= 1024 * 1024) clean["image"] = saved["image"];
}
inline void initialise(QVariantMap &entry) {
    entry["target"] = "desktop";
    entry["action"] = "front";
    entry["sensor"] = "";
    entry["source"] = "";
    entry["image"] = "";
    entry["symbol"] = "grid";
}
}
