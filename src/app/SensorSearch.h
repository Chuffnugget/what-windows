#pragma once
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QVariantMap>

// Shared by the main Sensor Browser and the tray/taskbar sensor picker.
namespace SensorSearch {
inline QString moduleName(const QString &source) {
    static const QHash<QString, QString> names{
        {"what", "WHAT"}, {"obs", "OBS Studio"}, {"network", "PC connectivity"},
        {"coretemp", "Core Temp"}, {"flux", "f.lux"}, {"hwinfo", "HWiNFO"}, {"icue", "iCUE"},
        {"nvidia", "NVIDIA"}, {"wallpaper", "Wallpaper Engine"}, {"voicemeeter", "Voicemeeter"},
        {"beacn", "BEACN"}, {"custom", "Custom"}, {"windows", "Windows"}};
    return names.value(source, source);
}

inline QString textFor(const QVariantMap &row) {
    const auto name = row.value("name").toString();
    const auto source = row.value("source").toString();
    const auto group = row.value("group").toString();
    QString text = (source.isEmpty() ? QStringLiteral("Other") : source) + " / " +
                   (group.isEmpty() ? QStringLiteral("General") : group) + " " + name;
    const auto label = moduleName(source);
    if (label.compare(source, Qt::CaseInsensitive) != 0)
        text += " " + label;
    for (const auto &key : {"categoryName", "deviceName"})
        if (row.contains(key) && row.value(key) != group)
            text += " " + row.value(key).toString();
    if (row.value("control") == "flux")
        text += " extended controls " + row.value("id").toString() + " " + row.value("keywords").toString();
    else if (row.value("control") == "ddc")
        text += " DDC/CI controls " + row.value("value").toString();
    const auto unit = row.value("unit").toString().trimmed();
    text += " " + unit;
    if (unit == QString::fromUtf8("°C") || unit == QString::fromUtf8("°F") ||
        unit == "C" || unit == "F" || unit == "K")
        text += " temperature temp";
    // Match complete usage labels. Upload and download rates have different meanings.
    static const QRegularExpression usageLabel(QStringLiteral(R"(\b(?:usage|utili[sz]ation|(?:work)?load)\b)"),
                                               QRegularExpression::CaseInsensitiveOption);
    if (name.contains(usageLabel))
        text += " usage load utilization utilisation";
    return text;
}

inline bool matches(const QString &text, const QString &id, const QStringList &words) {
    // Full IDs are useful when pasted. Short words and numbers must not match
    // arbitrary parts of a device hash (for example the 2 in "LED 2").
    for (const auto &word : words)
        if (!text.contains(word, Qt::CaseInsensitive) && word.compare(id, Qt::CaseInsensitive) != 0)
            return false;
    return true;
}
} // namespace SensorSearch
