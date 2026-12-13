#pragma once

#include <QByteArray>
#include <QString>
#include <vector>

namespace voicemeeter {
// The Remote API uses case-insensitive ASCII paths. Wire IDs are stable across
// editions. Parameters with write-only semantics are available in the local editor.
struct Control {
    QByteArray id, path;
    QString name;
    double minimum, maximum, step;
    QString unit;
    bool toggle;
};

inline std::vector<Control> channelControls(int edition, bool strip, int index, int physical) {
    std::vector<Control> controls;
    auto toggle = [&](const char *id, const char *path, const char *name) {
        controls.push_back({id, path, QString::fromLatin1(name), 0, 1, 1, {}, true});
    };
    auto number = [&](const char *id, const char *path, const char *name, double low, double high,
                      double step = 0.1, const char *unit = "") {
        controls.push_back(
            {id, path, QString::fromLatin1(name), low, high, step, QString::fromLatin1(unit), false});
    };
    if (strip) {
        toggle("solo", "Solo", "Solo");
        if (index < physical)
            toggle("mono", "Mono", "Mono");
        else
            toggle("mute_centre", "MC", "Mute centre");
        const int aCount = edition == 1 ? 1 : edition == 2 ? 3 : 5;
        const int bCount = edition;
        for (char letter : {'A', 'B'}) {
            for (int route = 1; route <= (letter == 'A' ? aCount : bCount); ++route) {
                auto path = QByteArray(1, letter) + QByteArray::number(route);
                controls.push_back({path.toLower(),
                                    path,
                                    QStringLiteral("Route to ") + QString::fromLatin1(path),
                                    0,
                                    1,
                                    1,
                                    {},
                                    true});
            }
        }
        number("pan_x", "Pan_x", "Pan horizontally", -0.5, 0.5, 0.01);
        number("pan_y", "Pan_y", "Pan vertically", index < physical ? 0.0 : -0.5,
               index < physical ? 1.0 : 0.5, 0.01);
        if (index < physical) {
            number("colour_x", "Color_x", "Intellipan colour X", -0.5, 0.5, 0.01);
            number("colour_y", "Color_y", "Intellipan colour Y", 0, 1, 0.01);
            toggle("vaio", "VAIO", "VAIO");
            if (edition == 1)
                number("audibility", "Audibility", "Audibility", 0, 10);
            if (edition >= 2) {
                number("comp", "Comp", "Compressor", 0, 10);
                number("gate", "Gate", "Noise gate", 0, 10);
                number("fx_x", "fx_x", "Effects X", -0.5, 0.5, 0.01);
                number("fx_y", "fx_y", "Effects Y", 0, 1, 0.01);
            }
            if (edition == 3) {
                number("denoiser", "Denoiser", "Denoiser", 0, 10);
                number("comp_in", "Comp.GainIn", "Compressor input gain", -24, 24, 0.1, "dB");
                number("comp_ratio", "Comp.Ratio", "Compressor ratio", 1, 8);
                number("comp_threshold", "Comp.Threshold", "Compressor threshold", -40, -3, 0.1, "dB");
                number("comp_attack", "Comp.Attack", "Compressor attack", 0, 200, 0.1, "ms");
                number("comp_release", "Comp.Release", "Compressor release", 0, 5000, 1, "ms");
                number("comp_knee", "Comp.Knee", "Compressor knee", 0, 1, 0.01);
                number("comp_out", "Comp.GainOut", "Compressor output gain", -24, 24, 0.1, "dB");
                toggle("comp_makeup", "Comp.MakeUp", "Compressor automatic makeup");
                number("gate_threshold", "Gate.Threshold", "Gate threshold", -60, -10, 0.1, "dB");
                number("gate_damping", "Gate.Damping", "Gate damping", -60, -10, 0.1, "dB");
                number("gate_sidechain", "Gate.BPSidechain", "Gate sidechain frequency", 100, 4000, 1, "Hz");
                number("gate_attack", "Gate.Attack", "Gate attack", 0, 1000, 0.1, "ms");
                number("gate_hold", "Gate.Hold", "Gate hold", 0, 5000, 1, "ms");
                number("gate_release", "Gate.Release", "Gate release", 0, 5000, 1, "ms");
                number("denoiser_threshold", "Denoiser.Threshold", "Denoiser threshold", 0, 10);
                toggle("denoiser_bypass", "Denoiser.Bypass", "Denoiser bypass");
                toggle("pitch", "Pitch.On", "Pitch effect");
                number("pitch_mix", "Pitch.DryWet", "Pitch dry / wet", -100, 100, 1, "%");
                number("pitch_value", "Pitch.PitchValue", "Pitch shift", -12, 12);
                number("pitch_low", "Pitch.LoFormant", "Low formant", -12, 12);
                number("pitch_mid", "Pitch.MedFormant", "Mid formant", -12, 12);
                number("pitch_high", "Pitch.HiFormant", "High formant", -12, 12);
                toggle("eq", "EQ.on", "Equalizer");
                toggle("eq_b", "EQ.AB", "Equalizer memory B");
            }
        } else {
            number("eq_low", "EQGain1", "Low EQ gain", -12, 12, 0.1, "dB");
            number("eq_mid", "EQGain2", "Mid EQ gain", -12, 12, 0.1, "dB");
            number("eq_high", "EQGain3", "High EQ gain", -12, 12, 0.1, "dB");
            if (edition >= 2) {
                number("karaoke", "Karaoke", "Karaoke mode", 0, 4, 1);
                number("mode", "Mode", "Input mode", 0, 15, 1);
            }
        }
        if (edition >= 2)
            number("limit", "Limit", "Limiter", -40, 12, 1, "dB");
        if (edition == 3) {
            for (int bus = 0; bus < 8; ++bus) {
                const auto n = QByteArray::number(bus);
                controls.push_back({"gain_layer_" + n, "GainLayer[" + n + "]",
                                    QStringLiteral("Gain for bus %1").arg(bus + 1), -60, 12, 0.1,
                                    QStringLiteral("dB"), false});
            }
            number("reverb", "Reverb", "Reverb send", 0, 10);
            number("delay", "Delay", "Delay send", 0, 10);
            number("fx1", "Fx1", "External FX 1 send", 0, 10);
            number("fx2", "Fx2", "External FX 2 send", 0, 10);
            toggle("post_reverb", "PostReverb", "Post-fader reverb");
            toggle("post_delay", "PostDelay", "Post-fader delay");
            toggle("post_fx1", "PostFx1", "Post-fader FX 1");
            toggle("post_fx2", "PostFx2", "Post-fader FX 2");
        }
    } else {
        number("mono", "Mono", "Stereo mode", 0, 2, 1);
        const char *modes[]{"Normal",  "Amix",     "Repeat",   "Composite", "Bmix",
                            "TVMix",   "UpMix21",  "UpMix41",  "UpMix61",   "CenterOnly",
                            "LFEOnly", "RearOnly", "LeftOnly", "RightOnly"};
        for (int i = 0; i < (edition == 1 ? 4 : 14); ++i) {
            const QByteArray mode(modes[i]);
            controls.push_back({"mode_" + mode.toLower(),
                                "mode." + mode,
                                QStringLiteral("Bus mode: ") + QString::fromLatin1(mode),
                                0,
                                1,
                                1,
                                {},
                                true});
        }
        if (index < physical)
            toggle("vaio", "VAIO", "VAIO");
        if (edition >= 2) {
            toggle("eq", "EQ.on", "Equalizer");
            toggle("eq_b", "EQ.AB", "Equalizer memory B");
            number("limit", "Limit", "Limiter", -20, 12, 1, "dB");
        }
        if (edition == 3) {
            toggle("monitor", "Monitor", "Monitor selection");
            toggle("sel", "Sel", "Bus selection");
            number("return_reverb", "ReturnReverb", "Reverb return", 0, 10);
            number("return_delay", "ReturnDelay", "Delay return", 0, 10);
            number("return_fx1", "ReturnFx1", "External FX 1 return", 0, 10);
            number("return_fx2", "ReturnFx2", "External FX 2 return", 0, 10);
        }
    }
    return controls;
}
} // namespace voicemeeter
