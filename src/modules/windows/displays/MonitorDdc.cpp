#include "MonitorDdc.h"
#include "Displays.h"
#include <QElapsedTimer>
#include <QSet>
#include <QThread>
#include <cctype>
#include <iterator>
#include <windows.h>
#include <lowlevelmonitorconfigurationapi.h>

namespace MonitorDdc {
namespace {
constexpr int brightness = 0x10, contrast = 0x12, input = 0x60;
constexpr int maxCapabilities = 16384;

// Consume one balanced MCCS group. A nested value such as 14(60 ...) is not an input list.
QByteArrayView group(QByteArrayView &text) {
    if (!text.startsWith('('))
        return {};
    int depth = 1;
    for (qsizetype i = 1; i < text.size(); ++i) {
        if (text[i] == '(' && ++depth > 16)
            return {};
        if (text[i] == ')' && --depth == 0) {
            const auto body = text.sliced(1, i - 1).trimmed();
            text = text.sliced(i + 1).trimmed();
            return body;
        }
    }
    return {};
}

int code(QByteArrayView &text) {
    qsizetype length = 0;
    while (length < text.size() && std::isxdigit(static_cast<unsigned char>(text[length])))
        ++length;
    if (length < 1 || length > 2)
        return -1;
    const int result = text.first(length).toInt(nullptr, 16);
    text = text.sliced(length).trimmed();
    return result;
}

QString inputLabel(int source) {
    // MCCS defines codes 01–12 (hex). Never guess what a vendor-specific code does.
    static const char *const labels[] = {
        "VGA 1",       "VGA 2",       "DVI 1",         "DVI 2",         "Composite 1", "Composite 2",
        "S-Video 1",   "S-Video 2",   "Tuner 1",       "Tuner 2",       "Tuner 3",     "Component 1",
        "Component 2", "Component 3", "DisplayPort 1", "DisplayPort 2", "HDMI 1",      "HDMI 2"};
    if (source >= 1 && source <= int(std::size(labels)))
        return QString::fromLatin1(labels[source - 1]);
    return "Input 0x" + QString::number(source, 16).toUpper();
}

bool contains(const QJsonArray &choices, int value) {
    for (const auto option : choices)
        if (option.toObject()["value"].toInt() == value)
            return true;
    return false;
}

int percent(detail::Reading level) {
    if (level.maximum < 1 || level.maximum > 65535 || level.value < 0 || level.value > level.maximum)
        return -1;
    return (level.value * 100 + level.maximum / 2) / level.maximum;
}

struct Sample {
    detail::Reading light, contrastLevel;
    QJsonObject row;
};

Sample sample(const detail::Device &device) {
    Sample s;
    s.light = device.read(brightness);
    s.contrastLevel = device.read(contrast);
    if (const int level = percent(s.light); level >= 0)
        s.row["brightness"] = level;
    if (const int level = percent(s.contrastLevel); level >= 0)
        s.row["contrast"] = level;
    // MCCS 0x60 selects the source in the low byte. A Dell P2319H can report HDMI 1 as 0x1111.
    const int raw = device.read(input).value;
    if (raw > 0 && raw <= 65535 && (raw & 0xff)) {
        const int selected = raw & 0xff;
        const auto choices = device.inputs();
        if (contains(choices, selected)) {
            s.row["input"] = selected;
            s.row["inputs"] = choices;
        }
    }
    return s;
}

QMap<QString, QString> currentSources(const QJsonObject &expected) {
    QJsonArray active;
    const auto names = Displays::activeSources(active);
    return detail::uniqueSources(expected, active, names);
}

using Handles = QMap<QString, HMONITOR>;

BOOL CALLBACK collectMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
        return FALSE;
    auto &handles = *reinterpret_cast<Handles *>(data);
    const auto name = QString::fromWCharArray(info.szDevice).toUpper();
    handles.insert(name, handles.contains(name) ? nullptr : monitor);
    return TRUE;
}

Handles handles() {
    Handles found;
    if (!EnumDisplayMonitors(nullptr, nullptr, collectMonitor, reinterpret_cast<LPARAM>(&found)))
        return {};
    return found;
}

struct Physical {
    PHYSICAL_MONITOR target{};

    explicit Physical(HMONITOR logical) {
        DWORD count = 0;
        if (!logical || !GetNumberOfPhysicalMonitorsFromHMONITOR(logical, &count) || count != 1)
            return;
        if (!GetPhysicalMonitorsFromHMONITOR(logical, 1, &target))
            target = {};
    }

    Physical(const Physical &) = delete;
    Physical &operator=(const Physical &) = delete;

    ~Physical() {
        if (target.hPhysicalMonitor)
            DestroyPhysicalMonitor(target.hPhysicalMonitor);
    }
};

QJsonArray readInputs(HANDLE monitor) {
    DWORD length = 0;
    if (!GetCapabilitiesStringLength(monitor, &length) || length < 2 || length > maxCapabilities)
        return {};
    QByteArray data(length, '\0');
    if (!CapabilitiesRequestAndCapabilitiesReply(monitor, data.data(), length))
        return {};
    const auto end = data.indexOf('\0');
    return end > 0 ? detail::parseInputs(QByteArrayView(data).first(end)) : QJsonArray{};
}

struct Cache {
    QElapsedTimer capabilityAge, unsupportedAge;
    QJsonArray inputs;
};

// Bounded by the active layout, with no shared mutable state across workers.
thread_local QMap<QString, Cache> cacheByMonitor;

void pruneCache(const QMap<QString, QString> &sources) {
    cacheByMonitor.removeIf([&](QMap<QString, Cache>::iterator it) { return !sources.contains(it.key()); });
}

detail::Device transport(HANDLE monitor, Cache &cache) {
    return {[monitor](int feature) {
                MC_VCP_CODE_TYPE type{};
                DWORD value = 0, maximum = 0;
                if (!GetVCPFeatureAndVCPFeatureReply(monitor, BYTE(feature), &type, &value, &maximum) ||
                    type != MC_SET_PARAMETER || value > 65535 || (feature != input && maximum > 65535))
                    return detail::Reading{};
                // VCP 60 is discrete, so the maximum returned by the driver is undefined.
                return detail::Reading{int(value), feature == input ? 0 : int(maximum)};
            },
            [monitor](int feature, int value) {
                return bool(SetVCPFeature(monitor, BYTE(feature), DWORD(value)));
            },
            [monitor, &cache] {
                // Capabilities strings can take seconds to retrieve. Never cache Windows handles.
                if (!cache.capabilityAge.isValid() ||
                    cache.capabilityAge.hasExpired(cache.inputs.isEmpty() ? 60000 : 300000)) {
                    cache.inputs = readInputs(monitor);
                    cache.capabilityAge.start();
                }
                return cache.inputs;
            }};
}
} // namespace

QJsonArray detail::parseInputs(QByteArrayView text) {
    if (text.size() > maxCapabilities || text.contains('\0'))
        return {};
    text = text.trimmed();
    auto root = group(text);
    if (!text.isEmpty())
        return {};
    QByteArrayView features;
    while (!root.isEmpty()) {
        const auto pos = root.indexOf('(');
        if (pos < 1)
            return {};
        const auto tag = root.first(pos).trimmed();
        root.slice(pos);
        const auto values = group(root);
        if (values.isNull())
            return {};
        if (!tag.compare("vcp", Qt::CaseInsensitive)) {
            if (!features.isNull())
                return {};
            features = values;
        }
    }
    QJsonArray choices;
    while (!features.isEmpty()) {
        const int feature = code(features);
        if (feature < 0)
            return {};
        if (!features.startsWith('(')) {
            if (feature == input)
                return {};
            continue;
        }
        auto values = group(features);
        if (values.isNull())
            return {};
        if (feature != input)
            continue;
        if (!choices.isEmpty() || values.isEmpty())
            return {};
        while (!values.isEmpty()) {
            const auto source = code(values);
            if (source < 1 || choices.size() >= 32 || contains(choices, source))
                return {};
            choices.append(QJsonObject{{"value", source}, {"label", inputLabel(source)}});
        }
    }
    return choices.size() >= 2 ? choices : QJsonArray{};
}

QMap<QString, QString> detail::uniqueSources(const QJsonObject &expected, const QJsonArray &active,
                                             const QMap<QString, QString> &names) {
    const auto layout = Displays::layout(expected);
    if (!expected["available"].toBool() || !Displays::validateLayout(layout).isEmpty() ||
        !Displays::matches(layout, Displays::layout({{"monitors", active}})))
        return {};
    QMap<QString, QString> sources;
    QSet<QString> seen;
    for (const auto entry : active) {
        const auto row = entry.toObject();
        const auto id = row["id"].toString();
        const auto gdi = names.value(id).toUpper();
        if (!row["enabled"].toBool() || row["mode"] != "extended" || gdi.isEmpty())
            continue;
        if (seen.contains(gdi))
            return {};
        seen.insert(gdi);
        sources.insert(id, gdi);
    }
    return sources;
}

QString detail::apply(const Device &device, const QString &feature, int value,
                      const std::function<bool()> &cancelled, QJsonObject &result) {
    result = {};
    const int vcp = feature == "brightness" ? brightness
                    : feature == "contrast" ? contrast
                    : feature == "input"    ? input
                                            : -1;
    if (vcp < 0 || (vcp == input ? (value < 1 || value > 255) : (value < 0 || value > 100)))
        return "Invalid DDC/CI setting";
    if (cancelled && cancelled())
        return "Monitor setting cancelled";
    auto before = sample(device);
    if (!before.row.contains(feature) || (vcp == input && !contains(before.row["inputs"].toArray(), value)))
        return "This DDC/CI setting is unavailable on the selected monitor";
    const auto current = vcp == input        ? Reading{before.row["input"].toInt(), 0}
                         : vcp == brightness ? before.light
                                             : before.contrastLevel;
    const int target = vcp == input ? value : (value * current.maximum + 50) / 100;
    // Recheck the source and permission after potentially slow I2C reads, immediately before writing.
    if (cancelled && cancelled())
        return "Monitor setting cancelled because permissions or connected displays changed";
    if (current.value == target) {
        result = before.row;
        return {};
    }
    if (!device.set(vcp, target))
        return "The monitor rejected the DDC/CI setting";
    if (vcp == input) {
        // The old cable may immediately lose its DDC channel. Do not retry or invent a readback.
        return {};
    }
    auto confirmed = device.read(vcp);
    if (confirmed.value != target || confirmed.maximum != current.maximum) {
        QThread::msleep(80);
        confirmed = device.read(vcp);
        if (confirmed.value != target || confirmed.maximum != current.maximum)
            return "The monitor did not confirm the new DDC/CI level";
    }
    result = before.row;
    result[feature] = percent(confirmed);
    return {};
}

QJsonObject scan(const QJsonObject &topology, bool refresh, const std::function<bool()> &cancelled) {
    if (cancelled && cancelled())
        return {};
    const auto sources = currentSources(topology);
    if (refresh)
        cacheByMonitor.clear();
    pruneCache(sources);
    const auto logical = handles();
    QJsonObject readings;
    for (auto it = sources.cbegin(); it != sources.cend(); ++it) {
        if (cancelled && cancelled())
            return {};
        auto &entry = cacheByMonitor[it.key()];
        if (entry.unsupportedAge.isValid() && !entry.unsupportedAge.hasExpired(60000))
            continue;
        Physical physical(logical.value(it.value()));
        if (!physical.target.hPhysicalMonitor)
            continue;
        const auto row = sample(transport(physical.target.hPhysicalMonitor, entry)).row;
        if (row.isEmpty())
            entry.unsupportedAge.start();
        else {
            entry.unsupportedAge.invalidate();
            readings.insert(it.key(), row);
        }
    }
    if ((cancelled && cancelled()) || (!readings.isEmpty() && currentSources(topology) != sources))
        return {};
    return readings;
}

QString write(const QJsonObject &topology, const QString &id, const QString &feature, int value,
              const std::function<bool()> &cancelled, QJsonObject &result) {
    result = {};
    if (cancelled && cancelled())
        return "Monitor setting cancelled";
    const auto sources = currentSources(topology);
    const auto source = sources.value(id);
    const auto logical = handles().value(source);
    Physical physical(logical);
    if (source.isEmpty() || !physical.target.hPhysicalMonitor)
        return "The monitor is disconnected, mirrored or no longer uniquely identifiable";
    pruneCache(sources);
    auto &entry = cacheByMonitor[id];
    if (feature == "input")
        entry.capabilityAge.invalidate();
    const auto device = transport(physical.target.hPhysicalMonitor, entry);
    return detail::apply(
        device, feature, value,
        [&] {
            if (currentSources(topology).value(id) != source || handles().value(source) != logical)
                return true;
            DWORD count = 0;
            return !GetNumberOfPhysicalMonitorsFromHMONITOR(logical, &count) || count != 1 ||
                   (cancelled && cancelled());
        },
        result);
}
} // namespace MonitorDdc
