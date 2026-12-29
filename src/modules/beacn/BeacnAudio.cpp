#include "BeacnAudio.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>

namespace BeacnAudio {
using Microsoft::WRL::ComPtr;

QString endpointName(const QString &adapter, const QString &description, bool capture) {
    // Look at the adapter and endpoint description separately. A Bluetooth
    // headset renamed "Game (BEACN Mix Create)" must never become a target.
    static const QStringList devices{"BEACN Mix Create", "BEACN Mix", "BEACN Studio", "BEACN Headset", "BEACN Mic"};
    static const QStringList playback{"System", "Chat", "Music", "Game", "Browser", "Aux 1 / Hardware",
                                      "Aux 2 / Hardware", "Aux 1", "Aux 2"};
    static const QStringList recording{"Audience Mix", "Voice Chat Mic", "VOD Track", "VOD Track 1",
                                       "VOD Track 2", "VOD Track 3"};
    const auto &known = capture ? recording : playback;
    if (!devices.contains(adapter.trimmed(), Qt::CaseInsensitive))
        return {};
    const auto label = description.trimmed();
    for (const auto &name : known)
        if (!name.compare(label, Qt::CaseInsensitive)) return name;
    return {};
}

namespace {
QString property(IPropertyStore *store, const PROPERTYKEY &key) {
    PROPVARIANT value{};
    QString result;
    if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
        result = QString::fromWCharArray(value.pwszVal);
    PropVariantClear(&value);
    return result;
}

template<typename Visit>
bool visitAudio(const QString &wanted, Visit visit) {
    const auto init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) return false;
    const auto cleanup = qScopeGuard([init] { if (SUCCEEDED(init)) CoUninitialize(); });
    ComPtr<IMMDeviceEnumerator> devices;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(devices.GetAddressOf())))) return false;
    int accepted = 0;
    for (const auto flow : {eRender, eCapture}) {
        ComPtr<IMMDeviceCollection> collection;
        UINT count = 0;
        if (FAILED(devices->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection)) ||
            FAILED(collection->GetCount(&count))) continue;
        for (UINT i = 0; i < count && accepted < 32; ++i) {
            ComPtr<IMMDevice> device;
            ComPtr<IPropertyStore> store;
            if (FAILED(collection->Item(i, &device)) || FAILED(device->OpenPropertyStore(STGM_READ, &store))) continue;
            const auto adapter = property(store.Get(), PKEY_DeviceInterface_FriendlyName);
            const auto name = endpointName(adapter, property(store.Get(), PKEY_Device_DeviceDesc), flow == eCapture);
            if (name.isEmpty()) continue;
            LPWSTR id = nullptr;
            if (FAILED(device->GetId(&id)) || !id) continue;
            const auto raw = QString::fromWCharArray(id).toLower().toUtf8();
            CoTaskMemFree(id);
            if (raw.isEmpty()) continue;
            const auto token = QStringLiteral("endpoint_") + QString::fromLatin1(
                QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex().left(20));
            if (!wanted.isEmpty() && wanted != token + "_volume" && wanted != token + "_mute") continue;
            ComPtr<IAudioEndpointVolume> endpoint;
            if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                        reinterpret_cast<void **>(endpoint.GetAddressOf())))) continue;
            ++accepted;
            const bool done = visit(token, name, flow == eCapture, endpoint.Get());
            if (done || !wanted.isEmpty()) return done;
        }
    }
    return false;
}

QByteArray readXml(const QString &path, qint64 limit) {
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink() || info.size() > limit) return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto data = file.read(limit + 1);
    if (data.size() > limit || file.error() != QFile::NoError || data.contains("<!DOCTYPE")) return {};
    return data;
}

bool startDocument(QXmlStreamReader &reader, QStringView root) {
    reader.setEntityExpansionLimit(0);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isDTD()) return false;
        if (reader.isStartElement()) return reader.name() == root;
    }
    return false;
}

bool completeDocument(QXmlStreamReader &reader) {
    // readNextStartElement stops at the closing tag, before malformed trailing
    // data or a second root would be reported.
    while (!reader.atEnd()) reader.readNext();
    return reader.isEndDocument() && !reader.hasError();
}

QString profileName(const QByteArray &xml) {
    QXmlStreamReader reader(xml);
    if (!startDocument(reader, u"lastLoadedProfiles")) return {};
    QString result;
    while (reader.readNextStartElement()) {
        if (reader.name() == u"MixerProfile") {
            if (!result.isEmpty()) return {};
            result = reader.attributes().value(u"lastLoadedProfile").toString();
            if (result.isEmpty()) return {};
        }
        reader.skipCurrentElement();
    }
    static const QRegularExpression valid(QStringLiteral(R"(\A[^\x00-\x1f\\/:*?"<>|]{1,160}\z)"));
    return !completeDocument(reader) || !valid.match(result).hasMatch() || result == "." || result == ".."
        ? QString() : result;
}

void flag(QVariantMap &out, const char *name, const QXmlStreamAttributes &attrs, const char16_t *key) {
    const auto value = attrs.value(QStringView(key));
    if (value == u"0" || value == u"1") out[name] = value == u"1";
}
void level(QVariantMap &out, const char *name, const QXmlStreamAttributes &attrs, const char16_t *key) {
    bool ok = false;
    const auto value = attrs.value(QStringView(key)).toDouble(&ok);
    if (ok && std::isfinite(value) && value >= 0. && value <= 1.)
        out[name] = std::round(value * 10000.) / 100.;
}
} // namespace

QStringList windowsDefaults() {
    const auto init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) return {};
    const auto cleanup = qScopeGuard([init] { if (SUCCEEDED(init)) CoUninitialize(); });
    ComPtr<IMMDeviceEnumerator> devices;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(devices.GetAddressOf())))) return {};
    QStringList names;
    // Keep a slot for a missing device so every existing HA sensor keeps its role.
    for (const auto flow : {eCapture, eRender}) {
        for (const auto role : {eConsole, eCommunications}) {
            ComPtr<IMMDevice> device;
            ComPtr<IPropertyStore> store;
            QString name;
            if (SUCCEEDED(devices->GetDefaultAudioEndpoint(flow, role, &device))
                && SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)))
                name = property(store.Get(), PKEY_Device_FriendlyName);
            names.append(name);
        }
    }
    return names;
}

QVariantList endpoints() {
    QVariantList rows;
    visitAudio({}, [&](const QString &id, const QString &name, bool capture, IAudioEndpointVolume *volume) {
        float gain = 0.f;
        BOOL muted = FALSE;
        QVariantMap row{{"id", id}, {"name", name}, {"capture", capture}};
        if (SUCCEEDED(volume->GetMasterVolumeLevelScalar(&gain)) && std::isfinite(gain) && gain >= 0 && gain <= 1)
            row["volume"] = qRound(gain * 100);
        if (SUCCEEDED(volume->GetMute(&muted))) row["mute"] = bool(muted);
        if (row.contains("volume") || row.contains("mute")) rows.append(row);
        return false;
    });
    std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
        return a.toMap().value("id").toString() < b.toMap().value("id").toString();
    });
    return rows;
}

bool setEndpoint(const QString &control, const QVariant &value, const std::function<bool()> &permitted) {
    if (!control.startsWith("endpoint_") || !permitted || !permitted()) return false;
    // Enumerate afresh on the serialized worker. An unplug or a change of
    // default device must never redirect an in-flight command. Send once.
    return visitAudio(control, [&](const QString &, const QString &, bool, IAudioEndpointVolume *volume) {
        if (control.endsWith("_mute")) {
            BOOL actual = FALSE;
            if (value.typeId() != QMetaType::Bool || FAILED(volume->GetMute(&actual)) || !permitted()) return false;
            if (bool(actual) == value.toBool()) return true;
            return SUCCEEDED(volume->SetMute(value.toBool(), nullptr)) && SUCCEEDED(volume->GetMute(&actual))
                && bool(actual) == value.toBool();
        }
        float actual = 0.f;
        const auto requested = value.toDouble();
        if ((value.typeId() != QMetaType::Double && value.typeId() != QMetaType::Int && value.typeId() != QMetaType::LongLong)
            || !std::isfinite(requested)
            || requested < 0 || requested > 100 || FAILED(volume->GetMasterVolumeLevelScalar(&actual))
            || !std::isfinite(actual) || actual < 0 || actual > 1 || !permitted())
            return false;
        const float target = float(requested / 100.);
        if (std::abs(actual - target) <= 0.0001f) return true;
        return SUCCEEDED(volume->SetMasterVolumeLevelScalar(target, nullptr))
            && SUCCEEDED(volume->GetMasterVolumeLevelScalar(&actual)) && std::abs(actual - target) <= 0.01f;
    });
}

QVariantMap profile(const QString &appData, const QString &mixerDirectory) {
    if (appData.isEmpty() || mixerDirectory.isEmpty()) return {};
    const auto selection = QDir(appData).filePath("lastLoaded.profiles");
    const auto marker = readXml(selection, 65536);
    const auto name = profileName(marker);
    if (name.isEmpty()) return {};
    const auto data = readXml(QDir(mixerDirectory).filePath(name + ".beacnMixer"), 2 * 1024 * 1024);
    QXmlStreamReader reader(data);
    if (!startDocument(reader, u"DSPData")) return {};
    QVariantMap result{{"name", name}};
    QVariantList channels;
    QSet<int> seen;
    static const QRegularExpression channel(QStringLiteral("^mixer[0-9]{1,2}$"));
    bool found = false, foundListeningDevice = false;
    while (reader.readNextStartElement()) {
        // Snapshot is a separate saved preset. Never treat it as the active mix.
        if (reader.name() != u"mixerTree") { reader.skipCurrentElement(); continue; }
        if (found) return {};
        found = true;
        while (reader.readNextStartElement()) {
            const auto attrs = reader.attributes();
            if (reader.name() == u"listeningDeviceTree") {
                if (foundListeningDevice) return {};
                foundListeningDevice = true;
                flag(result, "listeningA", attrs, u"topListeningDeviceSelected");
                level(result, "listeningVolumeA", attrs, u"topListeningDevicevol");
                level(result, "listeningVolumeB", attrs, u"bottomListeningDeviceVol");
            } else if (channel.matchView(reader.name()).hasMatch()) {
                bool ok = false;
                const int type = attrs.value(u"bartonKnobType").toInt(&ok);
                const auto label = attrs.value(u"mixerName").toString().simplified().left(80);
                if (ok && type > 0 && type <= 31 && !label.isEmpty()) {
                    if (seen.contains(type)) return {};
                    seen.insert(type);
                    QVariantMap row{{"type",type},{"name",label}};
                    level(row, "personal", attrs, u"mixerHPLevel");
                    level(row, "audience", attrs, u"mixerBroadcastLevel");
                    flag(row, "linked", attrs, u"mixerFadersLinked");
                    flag(row, "personalMuted", attrs, u"mixerHPMute");
                    flag(row, "audienceMuted", attrs, u"mixerBroadcastMute");
                    flag(row, "chatMuted", attrs, u"mixerChatMute");
                    flag(row, "vod1Muted", attrs, u"mixerVodTrackMute");
                    flag(row, "vod2Muted", attrs, u"mixerVodTrack2Mute");
                    flag(row, "vod3Muted", attrs, u"mixerVodTrack3Mute");
                    channels.append(row);
                }
            }
            reader.skipCurrentElement();
        }
    }
    if (!completeDocument(reader) || channels.isEmpty() || readXml(selection, 65536) != marker) return {};
    result["channels"] = channels;
    return result;
}

QVariantMap currentProfile() {
    const auto docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const auto roaming = qEnvironmentVariable("APPDATA");
    if (docs.isEmpty() || roaming.isEmpty()) return {};
    return profile(QDir(roaming).filePath("BEACN"), QDir(docs).filePath("BEACN/profiles/MixerProfiles"));
}

void addToSnapshot(QVariantMap &state, const QVariantList &audio, const QVariantMap &saved,
                   const QStringList &defaults) {
    QVariantList controls;
    for (const auto &item : audio) {
        const auto row = item.toMap();
        const auto id = row.value("id").toString();
        const auto label = row.value("name").toString();
        for (const auto *key : {"volume", "mute"}) {
            if (!row.contains(key)) continue;
            const bool mute = key == QStringLiteral("mute");
            controls.append(QVariantMap{{"id", id + "_" + key}, {"name", "Windows · " + label + (mute ? " mute" : " volume")},
                {"kind", mute ? "switch" : "number"}, {"available", true}, {"value", row.value(key)},
                {"min", 0}, {"max", 100}, {"step", 1}});
        }
    }
    const bool driver = state.value("driver_connected", state.value("connected")).toBool();
    state["audio_mode"] = true;
    state["driver_connected"] = driver;
    state["connected"] = driver || !audio.isEmpty();
    state["ready"] = !controls.isEmpty();
    state["discovering"] = false;
    state["controls"] = controls;
    state["endpoints"] = audio;
    state["saved_profile"] = saved;
    state["channels"] = QVariantList{};
    state["global"] = QVariantMap{{"windowsDefaults", defaults}};
    state["unsupported_controls"] = QStringList{};
    state["command_status"] = QString();
    state["compatibility_warning"] = QString();
    state["status"] = (audio.isEmpty() ? QStringLiteral("No active BEACN audio endpoints in Windows.")
                         : QStringLiteral("BEACN · %1 Windows audio endpoints ready.").arg(audio.size()))
        + (saved.isEmpty() ? " No saved Live Profile found." : " Saved Live Profile available.")
        + " App-only controls unavailable on this version.";
}
} // namespace BeacnAudio
