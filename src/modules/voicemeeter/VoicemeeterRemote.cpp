#include "VoicemeeterRemote.h"
#include "VoicemeeterControls.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSettings>
#include <algorithm>
#include <array>
#include <type_traits>
#include <cmath>

namespace {
struct Mixer {
    const char *name;
    int strips, buses, hardwareStrips, physicalBuses;
};

constexpr std::array<Mixer, 3> mixers{
    {{"Standard", 3, 2, 2, 1}, {"Banana", 5, 5, 3, 3}, {"Potato", 8, 8, 5, 5}}};

QString installedDll() {
    const QString key = QStringLiteral(
        "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\VB:Voicemeeter {17359A74-1236-5467}");
    for (auto view : {QSettings::Registry32Format, QSettings::Registry64Format}) {
        QSettings registration(key, view);
        QString folder = registration.value("InstallLocation").toString().trimmed();
        if (folder.isEmpty()) {
            const QString command = registration.value("UninstallString").toString().trimmed();
            // The vendor has shipped both quoted and unquoted paths containing spaces.
            const auto end = command.indexOf(".exe", 0, Qt::CaseInsensitive);
            if (end < 0)
                continue;
            QString executable = command.left(end + 4);
            if (executable.startsWith('"'))
                executable.remove(0, 1);
            if (!QDir::isAbsolutePath(executable))
                continue;
            folder = QFileInfo(executable).absolutePath();
        }
        if (!QDir::isAbsolutePath(folder))
            continue;
        const QFileInfo dll(QDir(folder).filePath("VoicemeeterRemote64.dll"));
        if (dll.isFile())
            return QDir::toNativeSeparators(dll.absoluteFilePath());
    }
    return {};
}

QByteArray prefix(bool strip, int index) {
    return QByteArray(strip ? "Strip[" : "Bus[") + QByteArray::number(index) + "].";
}

QString fallbackLabel(const Mixer &mixer, bool strip, int index) {
    if (strip) {
        if (index < mixer.hardwareStrips)
            return QString("Hardware input %1").arg(index + 1);
        constexpr std::array labels{"Virtual input", "Virtual AUX", "Virtual VAIO3"};
        return QString::fromLatin1(labels[index - mixer.hardwareStrips]);
    }
    if (mixer.buses == 2)
        return index == 0 ? "Bus A" : "Bus B";
    if (index < mixer.physicalBuses)
        return QString("Bus A%1").arg(index + 1);
    return QString("Bus B%1").arg(index - mixer.physicalBuses + 1);
}
} // namespace

VoicemeeterRemote::~VoicemeeterRemote() {
    disconnect();
}

void VoicemeeterRemote::disconnect() {
    buttons_.disconnect(loggedIn_ ? api_.customButton : nullptr);
    if (!stopAudio().isEmpty() && audio_) {
        // An old driver can fail unregistering. Its realtime callback may still
        // run. Keep that callback's data and DLL alive until process exit.
        audio_->gain.store(1.0f);
        audio_.release();
        // Keep our existing LoadLibrary reference. No lookup by address is necessary.
        if (library_) {
            if (loggedIn_)
                api_.logout();
            api_ = {};
            library_ = nullptr;
            loggedIn_ = false;
        }
    }
    if (loggedIn_)
        api_.logout();
    loggedIn_ = false;
    cached_ = {};
    if (library_) {
        api_ = {};
        FreeLibrary(library_);
        library_ = nullptr;
    }
}

QString VoicemeeterRemote::connectApi() {
    if (!api_.login) {
        const auto path = installedDll();
        if (path.isEmpty())
            return "Voicemeeter Remote API was not found. Install Voicemeeter on this PC.";
        library_ = LoadLibraryExW(reinterpret_cast<LPCWSTR>(path.utf16()), nullptr,
                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library_)
            return "Windows could not load the installed Voicemeeter Remote API. Check that the DLL supports this build of WHAT.";
        const auto symbol = [this](auto &fn, const char *name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(library_, name));
            return fn != nullptr;
        };
        if (!symbol(api_.login, "VBVMR_Login") || !symbol(api_.logout, "VBVMR_Logout") ||
            !symbol(api_.dirty, "VBVMR_IsParametersDirty") ||
            !symbol(api_.type, "VBVMR_GetVoicemeeterType") ||
            !symbol(api_.version, "VBVMR_GetVoicemeeterVersion") ||
            !symbol(api_.getFloat, "VBVMR_GetParameterFloat") ||
            !symbol(api_.getString, "VBVMR_GetParameterStringW") ||
            !symbol(api_.setFloat, "VBVMR_SetParameterFloat")) {
            api_ = {};
            FreeLibrary(library_);
            library_ = nullptr;
            return "The installed Voicemeeter Remote API is missing required functions.";
        }
        symbol(api_.setString, "VBVMR_SetParameterStringW");
        symbol(api_.script, "VBVMR_SetParametersW");
        symbol(api_.launch, "VBVMR_RunVoicemeeter");
        symbol(api_.level, "VBVMR_GetLevel");
        symbol(api_.midi, "VBVMR_GetMidiMessage");
        symbol(api_.midiSend, "VBVMR_SendMidiMessage");
        symbol(api_.inputCount, "VBVMR_Input_GetDeviceNumber");
        symbol(api_.inputDescription, "VBVMR_Input_GetDeviceDescW");
        symbol(api_.outputCount, "VBVMR_Output_GetDeviceNumber");
        symbol(api_.outputDescription, "VBVMR_Output_GetDeviceDescW");
        symbol(api_.macroDirty, "VBVMR_MacroButton_IsDirty");
        symbol(api_.macroGet, "VBVMR_MacroButton_GetStatus");
        symbol(api_.macroSet, "VBVMR_MacroButton_SetStatus");
        symbol(api_.audioRegister, "VBVMR_AudioCallbackRegister");
        symbol(api_.audioStart, "VBVMR_AudioCallbackStart");
        symbol(api_.audioStop, "VBVMR_AudioCallbackStop");
        symbol(api_.audioUnregister, "VBVMR_AudioCallbackUnregister");
        symbol(api_.customButton, "VBVMR_SetCustomButton");
    }
    if (!loggedIn_) {
        const auto result = api_.login();
        if (result < 0)
            return QString(
                       "Voicemeeter Remote API login failed (%1). Check the available Remote API connections.")
                .arg(result);
        // Code 1 registers the client even while the mixer is stopped.
        loggedIn_ = true;
    }
    return {};
}

QJsonObject VoicemeeterRemote::read() {
    const auto unavailable = [this](const QString &status) {
        cached_ = {{"connected", false},
                   {"status", status},
                   {"channels", QJsonArray{}},
                   {"capabilities", capabilities()}};
        return cached_;
    };
    const auto serverGone = [&] {
        // These resources can be registered before the first complete snapshot.
        // With the server gone, its button slots are gone too. Only the local
        // receiver and client-side audio registration need to be released.
        buttons_.disconnect(nullptr);
        stopAudio();
        return unavailable("Voicemeeter is not ready. Start the mixer to see its channels.");
    };
    const auto error = connectApi();
    if (!error.isEmpty())
        return unavailable(error);
    long type = 0, version = 0;
    const auto dirty = api_.dirty();
    if (dirty == -1) {
        disconnect();
        return unavailable("Voicemeeter lost the Remote API client. Reconnecting…");
    }
    const long typeResult = api_.type(&type);
    if (dirty == -2 || typeResult == -2 || (typeResult == 0 && type == 0))
        return serverGone();
    const long versionResult = api_.version(&version);
    if (versionResult == -2)
        return serverGone();
    if (dirty < 0 || typeResult != 0 || versionResult != 0)
        return unavailable("Voicemeeter has not supplied its mixer information yet.");
    if (type < 1 || type > long(mixers.size()))
        return unavailable("This edition of Voicemeeter is unsupported.");
    const auto &mixer = mixers[type - 1];
    const quint32 v = static_cast<quint32>(version);
    // A device/sample-rate change is signalled on the realtime thread. The
    // worker restarts the stream, preserving the chosen insert and gain.
    if (audio_ && audio_->changed.exchange(false)) {
        const long stopped = api_.audioStop();
        audio_->restartFailed = (stopped != 0 && stopped != -2) || api_.audioStart() != 0;
    }
    const QString versionText =
        QString("%1.%2.%3.%4").arg(v >> 24).arg((v >> 16) & 255).arg((v >> 8) & 255).arg(v & 255);
    if (!dirty && cached_.value("connected").toBool() && cached_.value("edition") == mixer.name &&
        cached_.value("version") == versionText) {
        updateLevels();
        return cached_;
    }

    QJsonArray channels;
    for (int n = 0; n < mixer.strips + mixer.buses; ++n) {
        const bool strip = n < mixer.strips;
        const int index = strip ? n : n - mixer.strips;
        const auto base = prefix(strip, index);
        float gain = 0, mute = 0;
        const long gainResult = api_.getFloat((base + "Gain").data(), &gain);
        const long muteResult = gainResult == 0 ? api_.getFloat((base + "Mute").data(), &mute) : gainResult;
        if (gainResult == -2 || muteResult == -2)
            return serverGone();
        if (gainResult != 0 || muteResult != 0 || !std::isfinite(gain) || gain < -60 || gain > 12 ||
            (mute != 0 && mute != 1))
            return unavailable("Voicemeeter has not supplied all channel parameters yet.");
        std::array<unsigned short, 512> label{};
        QString name;
        if (api_.getString((base + "Label").data(), label.data()) == 0) {
            label.back() = 0;
            name = QString::fromUtf16(reinterpret_cast<const char16_t *>(label.data())).trimmed().left(96);
        }
        QJsonArray controls;
        const auto descriptors = voicemeeter::channelControls(
            type, strip, index, strip ? mixer.hardwareStrips : mixer.physicalBuses);
        for (const auto &d : descriptors) {
            float v = 0;
            if (api_.getFloat((base + d.path).data(), &v) != 0 || !std::isfinite(v) || v < d.minimum ||
                v > d.maximum || (d.toggle && v != 0 && v != 1))
                continue;
            QJsonObject control{{"id", QString::fromLatin1(d.id)},
                                {"name", d.name},
                                {"type", d.toggle ? "switch" : "number"},
                                {"value", d.toggle ? QJsonValue(v != 0) : QJsonValue(double(v))}};
            if (!d.toggle) {
                control["min"] = d.minimum;
                control["max"] = d.maximum;
                control["step"] = d.step;
                if (!d.unit.isEmpty())
                    control["unit"] = d.unit;
            }
            controls.append(control);
        }
        channels.append(QJsonObject{{"id", QString(strip ? "strip_%1" : "bus_%1").arg(index)},
                                    {"name", name.isEmpty() ? fallbackLabel(mixer, strip, index) : name},
                                    {"gain", gain},
                                    {"controls", controls},
                                    {"muted", mute != 0}});
    }
    cached_ = {{"connected", true},
               {"edition", mixer.name},
               {"version", versionText},
               {"channels", channels},
               {"capabilities", capabilities(type == 3 && v >= 0x03010209)},
               {"status", "Connected"}};
    updateLevels();
    return cached_;
}

QString VoicemeeterRemote::set(const QJsonObject &args, const std::function<bool()> &cancelled) {
    const auto id = args.value("channel").toString(), parameter = args.value("parameter").toString();
    const auto value = args.value("value");
    static const QRegularExpression channel(R"(\A(strip|bus)_([0-7])\z)");
    const auto match = channel.match(id);
    if (args.size() != 3 || !match.hasMatch() || parameter.isEmpty() || parameter.size() > 64)
        return "Invalid Voicemeeter channel or control.";
    if (cancelled())
        return "Voicemeeter command expired or its permission changed.";
    const auto state = read();
    if (!state["connected"].toBool())
        return state["status"].toString();
    const auto channels = state["channels"].toArray();
    const auto selected = std::find_if(channels.begin(), channels.end(),
                                       [&](const QJsonValue &c) { return c.toObject()["id"] == id; });
    if (selected == channels.end())
        return "This channel is unavailable on the current Voicemeeter edition.";
    const bool strip = match.captured(1) == "strip";
    const int index = match.captured(2).toInt();
    const auto base = prefix(strip, index);
    QByteArray path;
    bool toggle = parameter == "mute";
    double lower = -60, upper = 12, step = 0.1;
    if (parameter == "gain" || toggle) {
        path = toggle ? "Mute" : "Gain";
    } else {
        const auto available = (*selected).toObject().value("controls").toArray();
        if (std::none_of(available.cbegin(), available.cend(),
                         [&](const QJsonValue &v) { return v.toObject().value("id") == parameter; }))
            return "This mixer control is unavailable.";
        const int edition = state["edition"] == "Standard" ? 1 : state["edition"] == "Banana" ? 2 : 3;
        const auto &mixer = mixers[edition - 1];
        const auto descriptors = voicemeeter::channelControls(
            edition, strip, index, strip ? mixer.hardwareStrips : mixer.physicalBuses);
        const auto descriptor =
            std::find_if(descriptors.begin(), descriptors.end(),
                         [&](const voicemeeter::Control &d) { return d.id == parameter.toLatin1(); });
        if (descriptor == descriptors.end())
            return "Unknown mixer control.";
        path = descriptor->path;
        toggle = descriptor->toggle;
        lower = descriptor->minimum;
        upper = descriptor->maximum;
        step = descriptor->step;
    }
    const double n = value.toDouble();
    if (toggle ? !value.isBool()
               : !value.isDouble() || !std::isfinite(n) || n < lower || n > upper ||
                     (step == 1 && std::trunc(n) != n))
        return "Invalid value for the selected mixer control.";
    auto key = base + path;
    if (cancelled())
        return "Voicemeeter command expired or its permission changed.";
    if (api_.setFloat(key.data(), value.isBool() ? float(value.toBool()) : float(value.toDouble())) != 0)
        return "Voicemeeter did not accept the channel change.";
    cached_.remove("version");
    return {};
}

QJsonArray VoicemeeterRemote::readings(const QJsonObject &state) {
    QJsonArray rows;
    if (!state["connected"].toBool())
        return rows;
    auto add = [&](QString key, QString group, QString name, QJsonValue value, QString kind,
                   QString unit = {}) {
        rows.append(QJsonObject{{"id", "voicemeeter_" + key},
                                {"source", "voicemeeter"},
                                {"group", group},
                                {"name", name},
                                {"kind", kind},
                                {"unit", unit},
                                {"value", value},
                                {"available", true},
                                {"type", 0},
                                {"recommended", false}});
    };
    add("edition", "Mixer", "Mixer edition", state["edition"], "text");
    add("version", "Mixer", "Mixer version", state["version"], "text");
    for (const auto &entry : state["channels"].toArray()) {
        const auto ch = entry.toObject();
        const auto id = ch["id"].toString(), name = ch["name"].toString();
        const QString group = id.startsWith("strip_") ? "Inputs" : "Outputs";
        add(id + "_gain", group, name + " gain", ch["gain"], "number", "dB");
        add(id + "_mute", group, name + " muted", ch["muted"], "binary");
        if (ch["level"].isDouble())
            add(id + "_level", group, name + " peak level", ch["level"], "number", "dBFS");
    }
    return rows;
}
