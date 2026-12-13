#include "VoicemeeterRemote.h"

#include <QRegularExpression>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace {
QJsonObject failure(const QString &reason) {
    return {{"ok", false}, {"error", reason}};
}

QJsonObject success(QJsonValue value = QJsonValue::Undefined) {
    QJsonObject result{{"ok", true}};
    if (!value.isUndefined())
        result.insert("value", value);
    return result;
}

QJsonObject checked(long code, QJsonValue value = QJsonValue::Undefined) {
    if (code == 0)
        return success(value);
    const char *message = code == -2   ? "Mixer is unavailable"
                          : code == -3 ? "Unsupported parameter or operation"
                          : code == -4 ? "Index out of range"
                                       : "Remote API call failed";
    return failure(QStringLiteral("%1 (SDK %2).").arg(QLatin1String(message)).arg(code));
}

bool integer(const QJsonValue &v, int low, int high) {
    const double n = v.toDouble();
    return v.isDouble() && std::isfinite(n) && n >= low && n <= high && std::trunc(n) == n;
}

bool validText(const QJsonValue &v, qsizetype maxChars) {
    return v.isString() && v.toString().size() <= maxChars && !v.toString().contains(QChar::Null);
}

using Wide = std::array<unsigned short, 512>;

QString fromWide(Wide &s) {
    s.back() = 0;
    return QString::fromUtf16(reinterpret_cast<const char16_t *>(s.data()));
}

unsigned short *asWide(QString &s) {
    static_assert(sizeof(QChar) == sizeof(unsigned short));
    return reinterpret_cast<unsigned short *>(s.data());
}

struct AudioInfo {
    long rate, samples;
};

struct AudioBuffer {
    long rate, samples, inputs, outputs;
    float *read[128], *write[128];
};

static_assert(std::atomic<long>::is_always_lock_free && std::atomic<float>::is_always_lock_free &&
              std::atomic_bool::is_always_lock_free);
} // namespace

QJsonArray VoicemeeterRemote::capabilities(bool supportsCustomButtons) const {
    QJsonArray result;
    auto add = [&](const char *name, bool supported) {
        if (supported)
            result.append(name);
    };
    add("get", api_.getFloat && api_.getString);
    add("set", api_.setFloat);
    add("set_string", api_.setString);
    add("script", api_.script);
    add("launch", api_.launch);
    add("level", api_.level);
    add("midi", api_.midi);
    add("midi_send", api_.midiSend);
    add("devices", api_.inputCount && api_.inputDescription && api_.outputCount && api_.outputDescription);
    add("macro_dirty", api_.macroDirty);
    add("macro_get", api_.macroGet);
    add("macro_set", api_.macroSet);
    add("custom_button", supportsCustomButtons && api_.customButton);
    add("custom_events", supportsCustomButtons && api_.customButton);
    const bool audio = api_.audioRegister && api_.audioStart && api_.audioStop && api_.audioUnregister;
    for (auto op : {"audio_start", "audio_stop", "audio_status", "audio_gain"})
        add(op, audio);
    return result;
}

QJsonObject VoicemeeterRemote::sampleMeter(const QString &channelId) const {
    if (!api_.level || !cached_.value("connected").toBool())
        return {};
    const QString edition = cached_.value("edition").toString();
    const int physical = edition == "Standard" ? 2 : edition == "Banana" ? 3 : 5;
    const int virtualStrips = edition == "Standard" ? 1 : edition == "Banana" ? 2 : 3;
    const int buses = edition == "Standard" ? 2 : edition == "Banana" ? 5 : 8;
    const bool strip = channelId.startsWith(QLatin1String("strip_"));
    if (strip ? channelId.size() != 7 : channelId.size() != 5 || !channelId.startsWith(QLatin1String("bus_")))
        return {};
    const int index = channelId.back().unicode() - '0';
    if (index < 0 || index >= (strip ? physical + virtualStrips : buses))
        return {};
    const int count = strip && index < physical ? 2 : 8;
    const int start = !strip             ? 8 * index
                      : index < physical ? 2 * index
                                         : 2 * physical + 8 * (index - physical);
    float peak = -1;
    for (int j = 0; j < count; ++j) {
        float level = 0;
        if (api_.level(strip ? 0 : 3, start + j, &level) == 0 && std::isfinite(level))
            peak = std::max(peak, level);
    }
    if (peak < 0)
        return {};
    // A finite floor represents digital silence in the sensor and the visible meter.
    const double db = 20.0 * std::log10(std::max(1.0e-6, double(peak)));
    return {{"level", std::round(db * 10) / 10}};
}

void VoicemeeterRemote::updateLevels() {
    if (!api_.level)
        return;
    auto channels = cached_.value("channels").toArray();
    bool changed = false;
    for (int i = 0; i < channels.size(); ++i) {
        auto channel = channels.at(i).toObject();
        const auto sample = sampleMeter(channel.value("id").toString());
        if (channel.value("level") == sample.value("level"))
            continue;
        channel.insert("level", sample.value("level")); // An undefined sample removes the entry.
        channels.replace(i, channel);
        changed = true;
    }
    if (changed)
        cached_["channels"] = channels;
}

QJsonObject VoicemeeterRemote::execute(const QJsonObject &args, const std::function<bool()> &cancelled,
                                       bool local) {
    if (!args.contains("op")) {
        const auto error = set(args, cancelled);
        return error.isEmpty() ? success() : failure(error);
    }
    if (!local)
        return failure("This operation is available only on the WHAT PC.");
    if (cancelled())
        return failure("The operation expired or its permission changed.");
    const auto error = connectApi();
    if (!error.isEmpty())
        return failure(error);
    const auto op = args.value("op").toString();
    if (!capabilities(true).contains(op) || op == "set_string")
        return failure("This operation is unavailable in the installed Remote API.");
    if (cancelled())
        return failure("The operation expired or its permission changed.");
    if (op.startsWith("audio_"))
        return audioOperation(args);
    if (op == "custom_button" || op == "custom_events") {
        long edition = 0, version = 0;
        if (api_.type(&edition) != 0 || edition != 3 || api_.version(&version) != 0 ||
            quint32(version) < 0x03010209)
            return failure("Mixer custom buttons require Voicemeeter Potato 3.1.2.9 or newer.");
        return buttons_.execute(api_.customButton, args);
    }
    if (op == "launch") {
        const auto type = args.value("type");
        if (!integer(type, 1, 6) && !integer(type, 10, 15) && !integer(type, 20, 23))
            return failure("Unknown mixer edition or utility.");
        return checked(api_.launch(type.toInt()));
    }
    if (op == "get" || op == "set") {
        static const QRegularExpression nameSyntax(QStringLiteral(
            R"(\A[A-Za-z][A-Za-z0-9_]*(?:(?:\[[0-9]+\]|\([0-9]+\))|\.[A-Za-z][A-Za-z0-9_]*)*\z)"));
        const auto name = args.value("name").toString();
        if (name.size() > 255 || !nameSyntax.match(name).hasMatch())
            return failure("Enter a Remote API parameter name, for example Strip[0].Gain.");
        auto key = name.toLatin1();
        const auto kind = args.value("kind").toString();
        if (kind != "number" && kind != "text")
            return failure("Choose number or text for the parameter type.");
        if (op == "get") {
            if (!read().value("connected").toBool())
                return failure("The mixer is unavailable.");
            if (kind == "text") {
                Wide value{};
                const auto rc = api_.getString(key.data(), value.data());
                return checked(rc, fromWide(value));
            }
            float value = 0;
            const auto rc = api_.getFloat(key.data(), &value);
            if (rc == 0 && !std::isfinite(value))
                return failure("The mixer supplied a non-finite number.");
            return checked(rc, value);
        }
        const auto value = args.value("value");
        long rc = -1;
        if (kind == "text") {
            if (!api_.setString || !validText(value, 511))
                return failure("Text writes require a supported Remote API and at most 511 characters.");
            auto s = value.toString();
            rc = api_.setString(key.data(), asWide(s));
        } else {
            const auto n = static_cast<float>(value.toDouble());
            if (!value.isDouble() || !std::isfinite(n))
                return failure("Enter a finite 32-bit number.");
            rc = api_.setFloat(key.data(), n);
        }
        if (rc == 0)
            cached_.remove("version");
        return checked(rc);
    }
    if (op == "script") {
        auto script = args.value("text").toString();
        if (script.trimmed().isEmpty() || !validText(args.value("text"), 24574))
            return failure("Enter a mixer script smaller than 48 KiB of UTF-16.");
        const auto rc = api_.script(asWide(script));
        cached_.remove("version"); // Earlier lines may have applied before an error.
        if (rc > 0)
            return failure(QStringLiteral("Voicemeeter reported a script error on line %1.").arg(rc));
        return checked(rc);
    }
    if (op == "level") {
        if (!integer(args.value("type"), 0, 3) || !integer(args.value("index"), 0, 63))
            return failure("Choose a meter type and valid audio channel.");
        float level = 0;
        const auto rc = api_.level(args.value("type").toInt(), args.value("index").toInt(), &level);
        if (rc == 0 && (!std::isfinite(level) || level < 0))
            return failure("The mixer supplied an invalid level.");
        return checked(rc, level);
    }
    if (op == "devices") {
        QJsonArray result;
        for (bool input : {true, false}) {
            const long n = (input ? api_.inputCount : api_.outputCount)();
            if (n < 0)
                return checked(n);
            if (n > 4096)
                return failure("The driver returned an invalid device count.");
            for (long i = 0; i < n; ++i) {
                if (cancelled())
                    return failure("Device enumeration was cancelled.");
                long type = 0;
                Wide name{}, id{};
                const long rc = (input ? api_.inputDescription
                                       : api_.outputDescription)(i, &type, name.data(), id.data());
                if (rc != 0)
                    return checked(rc);
                result.append(QJsonObject{{"direction", input ? "input" : "output"},
                                          {"index", int(i)},
                                          {"type", int(type)},
                                          {"name", fromWide(name)},
                                          {"hardware_id", fromWide(id)}});
            }
        }
        return success(result);
    }
    if (op == "midi") {
        std::array<unsigned char, 1024> bytes{};
        const auto n = api_.midi(bytes.data(), long(bytes.size()));
        if (n == -5 || n == -6)
            return success(QJsonArray{});
        if (n < 0)
            return checked(n);
        if (n > long(bytes.size()))
            return failure("Invalid MIDI byte count returned by driver.");
        QJsonArray result;
        for (long i = 0; i < n; ++i)
            result.append(int(bytes[i]));
        return success(result);
    }
    if (op == "midi_send") {
        const auto list = args.value("bytes").toArray();
        if (list.isEmpty() || list.size() > 4096)
            return failure("Supply between 1 and 4096 MIDI bytes.");
        std::array<unsigned char, 4096> bytes{};
        for (int i = 0; i < list.size(); ++i) {
            if (!integer(list.at(i), 0, 255))
                return failure("MIDI bytes must be integers from 0 to 255.");
            bytes[i] = static_cast<unsigned char>(list.at(i).toInt());
        }
        const auto n = api_.midiSend(bytes.data(), long(list.size()));
        if (n < 0)
            return checked(n);
        if (n != list.size())
            return failure(QStringLiteral("Voicemeeter sent %1 of %2 MIDI bytes.").arg(n).arg(list.size()));
        return success(int(n));
    }
    if (op == "macro_dirty") {
        const auto rc = api_.macroDirty();
        return rc < 0 ? checked(rc) : success(int(rc));
    }
    const int mode = args.value("mode").toInt(-1);
    if (!integer(args.value("mode"), 0, 4) || mode == 1 || !integer(args.value("index"), 0, 79))
        return failure("Choose a valid MacroButton index and mode.");
    const int index = args.value("index").toInt();
    if (op == "macro_get") {
        float value = 0;
        const auto rc = api_.macroGet(index, &value, mode);
        if (rc == 0 && !std::isfinite(value))
            return failure("The mixer supplied an invalid button state.");
        return checked(rc, mode == 4 ? QJsonValue(value) : QJsonValue(value != 0));
    }
    const auto value = args.value("value");
    if (mode == 4 ? !integer(value, 0, 8) : !value.isBool())
        return failure("A button state must be on or off. A button colour must be between 0 and 8.");
    return checked(api_.macroSet(index, mode == 4 ? float(value.toInt()) : float(value.toBool()), mode));
}

long WINAPI VoicemeeterRemote::processAudio(void *user, long command, void *data, long) {
    // The vendor calls this on its realtime thread. Do not allocate, lock, log or call Qt here.
    auto &s = *static_cast<AudioState *>(user);
    if (command == 1 && data) {
        const auto *info = static_cast<const AudioInfo *>(data);
        s.rate.store(info->rate, std::memory_order_relaxed);
        s.samples.store(info->samples, std::memory_order_relaxed);
        s.streaming.store(true, std::memory_order_relaxed);
    } else if (command == 2 || command == 3) {
        s.streaming.store(false, std::memory_order_relaxed);
        if (command == 3)
            s.changed.store(true, std::memory_order_relaxed);
    } else if ((command == 10 || command == 11 || command == 20) && data) {
        const auto &buf = *static_cast<const AudioBuffer *>(data);
        if (buf.inputs < buf.outputs || buf.outputs < 0 || buf.inputs > 128 || buf.samples < 0 ||
            buf.samples > 65536)
            return 0;
        const auto offset = command == 20 ? buf.inputs - buf.outputs : 0;
        const auto gain = s.gain.load(std::memory_order_relaxed);
        for (long c = 0; c < buf.outputs; ++c) {
            const auto *src = buf.read[offset + c];
            auto *dst = buf.write[c];
            if (!src || !dst)
                continue;
            if (gain == 1.0f) {
                if (dst != src)
                    std::memmove(dst, src, size_t(buf.samples) * sizeof(float));
            } else {
                for (long i = 0; i < buf.samples; ++i)
                    dst[i] = src[i] * gain;
            }
        }
        s.inputs.store(buf.inputs, std::memory_order_relaxed);
        s.outputs.store(buf.outputs, std::memory_order_relaxed);
        s.buffers.fetch_add(1, std::memory_order_relaxed);
    }
    return 0;
}

QString VoicemeeterRemote::stopAudio() {
    if (!audio_)
        return {};
    const auto stop = api_.audioStop();
    const auto unregister = api_.audioUnregister(); // Also stops processing.
    if (unregister != 0 && unregister != 1)
        return QStringLiteral("Could not unregister the audio callback (SDK %1).").arg(unregister);
    audio_.reset();
    return stop == 0 || stop == -2
               ? QString{}
               : QStringLiteral("Audio callback released after stop returned %1.").arg(stop);
}

QJsonObject VoicemeeterRemote::audioOperation(const QJsonObject &args) {
    const auto op = args.value("op").toString();
    if (op == "audio_stop") {
        const auto error = stopAudio();
        return error.isEmpty() ? success() : failure(error);
    }
    if (op == "audio_status") {
        QJsonObject state{{"registered", bool(audio_)}};
        if (audio_) {
            state["streaming"] = audio_->streaming.load();
            state["restart_required"] = audio_->changed.load() || audio_->restartFailed;
            state["sample_rate"] = int(audio_->rate.load());
            state["samples_per_frame"] = int(audio_->samples.load());
            state["buffers"] = int(audio_->buffers.load());
            state["inputs"] = int(audio_->inputs.load());
            state["outputs"] = int(audio_->outputs.load());
            state["gain_db"] = audio_->gainDb;
            state["mode_mask"] = int(audio_->mode);
        }
        return success(state);
    }
    if (op == "audio_gain") {
        const auto gain = args.value("value");
        const double db = gain.toDouble();
        if (!audio_ || !gain.isDouble() || !std::isfinite(db) || db < -60 || db > 12)
            return failure("Start an insert and choose a gain between -60 and +12 dB.");
        audio_->gainDb = db;
        audio_->gain.store(float(std::pow(10.0, db / 20.0)), std::memory_order_relaxed);
        return success();
    }
    if (audio_)
        return failure("Stop the current audio insert before starting another.");
    const auto mode = args.value("mode").toString();
    constexpr std::array modes{"input", "output", "input_output", "main", "input_main", "output_main", "all"};
    const auto position = std::find_if(modes.begin(), modes.end(),
                                       [&](const char *label) { return mode == QLatin1String(label); });
    if (position == modes.end())
        return failure("Choose a valid combination of input, output and main inserts.");
    const long flag = long(position - modes.begin() + 1);
    auto context = std::make_unique<AudioState>();
    char client[64] = "WHAT";
    const long registered = api_.audioRegister(flag, processAudio, context.get(), client);
    if (registered == 1) {
        client[63] = 0;
        return failure(
            QStringLiteral("This audio insert is in use by %1.").arg(QString::fromLocal8Bit(client)));
    }
    if (registered != 0)
        return checked(registered);
    audio_ = std::move(context);
    audio_->mode = flag;
    const auto rc = api_.audioStart();
    if (rc != 0) {
        const auto error = stopAudio();
        if (!error.isEmpty())
            return failure(error);
    }
    return checked(rc);
}
