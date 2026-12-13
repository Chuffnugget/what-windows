.pragma library

// Indexed examples start at the first cell, stream or preset. The local SDK editor
// keeps the address editable for the other indices and for newer vendor parameters.
function presets(edition, channelId) {
    const version = {Standard: 1, Banana: 2, Potato: 3}[edition];
    if (!version) return [];
    const result = [];
    function add(group, prefix, fields, kind = "number", access = "both") {
        for (const field of fields.split(" ")) {
            result.push({group, label: field, name: prefix + field, kind, access});
        }
    }
    const match = /^(strip|bus)_([0-7])$/.exec(channelId || "");
    const strip = match && match[1] === "strip";
    const index = match ? Number(match[2]) : 0;
    const stripCount = [0, 3, 5, 8][version];
    const busCount = [0, 2, 5, 8][version];
    const physical = index < (strip ? [0, 2, 3, 5] : [0, 1, 3, 5])[version];
    const routes = [null, "A1 B1", "A1 A2 A3 B1 B2", "A1 A2 A3 A4 A5 B1 B2 B3"][version];
    if (match && index < (strip ? stripCount : busCount)) {
        const target = (strip ? "Strip[" : "Bus[") + index + "].";
        const group = strip ? "Input strip" : "Output bus";
        add(group, target, "Gain Mute Mono");
        add(group, target, "Label", "text");
        add(group, target, "FadeTo FadeBy", "text", "write");
        if (physical) {
            add("Audio device", target, "device.name", "text", "read");
            add("Audio device", target, "device.sr", "number", "read");
            add("Audio device", target, "device.wdm device.ks device.mme", "text", "write");
            if (!strip && index === 0) add("Audio device", target, "device.asio", "text", "write");
            add(group, target, "VAIO");
        }
        if (strip) {
            add(group, target, "Solo Pan_x Pan_y");
            add("Bus routing", target, routes);
            if (physical) {
                add(group, target, "Color_x Color_y");
                if (version === 1) add(group, target, "Audibility");
                if (version >= 2) add(group, target, "fx_x fx_y Comp Gate");
                if (version === 3) {
                    add("Compressor", target + "Comp.", "GainIn Ratio Threshold Attack Release Knee GainOut MakeUp");
                    add("Gate", target + "Gate.", "Threshold Damping BPSidechain Attack Hold Release");
                    add("Denoiser", target, "Denoiser Denoiser.Threshold Denoiser.Bypass");
                    add("Pitch", target + "Pitch.", "On DryWet PitchValue LoFormant MedFormant HiFormant");
                    add("Pitch", target, "Pitch.RecallPreset", "number", "write");
                }
            } else {
                add(group, target, "MC EQGain1 EQGain2 EQGain3");
                if (version >= 2) add(group, target, "Karaoke Mode");
                if (version === 3) {
                    add("App mixer", target, "App[0].Gain App[0].Mute", "number", "write");
                    add("App mixer", target, "AppGain AppMute", "text", "write");
                }
            }
            if (version >= 2) add(group, target, "Limit");
            if (version === 3) {
                add("Bus routing", target, "GainLayer[0]");
                add("FX sends", target, "Reverb Delay Fx1 Fx2 PostReverb PostDelay PostFx1 PostFx2");
            }
        } else {
            add("Bus modes", target + "mode.", "normal Amix Repeat Composite");
            if (version >= 2) {
                add("Bus modes", target + "mode.", "Bmix TVMix UpMix21 UpMix41 UpMix61 CenterOnly LFEOnly RearOnly LeftOnly RightOnly");
                add(group, target, "Limit");
            }
            if (version === 3) add(group, target, "Sel Monitor ReturnReverb ReturnDelay ReturnFx1 ReturnFx2");
        }
        if ((!strip && version >= 2) || (strip && physical && version === 3)) {
            add("Equalizer", target, "EQ.on EQ.AB");
            add("Equalizer", target + "EQ.channel[0].cell[0].", "on type f gain q");
            if (!strip) add("Equalizer", target + "EQ.channel[0].", "Trim Delay");
        }
    }
    if (version === 3) add("Internal FX", "Fx.", "Reverb.On Reverb.AB Delay.On Delay.AB");
    add("Patch", "Patch.", "asio[0]");
    if (version >= 2) add("Patch", "Patch.", "OutA2[0] OutA3[0] composite[0] insert[0] PostFaderComposite PostFxInsert");
    if (version === 3) add("Patch", "Patch.", "OutA4[0] OutA5[0]");
    add("System settings", "Option.", "sr ASIOsr delay[0] buffer.mme buffer.wdm buffer.ks buffer.asio mode.exclusif mode.swift");
    if (version >= 2) add("System settings", "Option.", "LimTypeIn[0] LimTypeOut[0]");
    if (version === 3) add("System settings", "Option.", "MonitorOnSEL SliderMode");
    if (version >= 2) {
        add("Recorder", "Recorder.", "stop play replay ff rew record pause", "number", "write");
        add("Recorder", "Recorder.", "load Prefix goto", "text", "write");
        add("Recorder", "Recorder.", "samplerate ArmStrip[0] ArmBus[0] mode.recbus mode.PlayOnLoad mode.Loop mode.MultiTrack bitResolution Channel PreRecTime kbps FileType gain");
        add("Recorder routing", "Recorder.", routes);
    }
    add("VBAN", "VBAN.", "Enable");
    for (const direction of ["in", "out"]) {
        const group = direction === "in" ? "VBAN input" : "VBAN output";
        const target = "VBAN." + direction + "stream[0].";
        add(group, target, "on port quality route");
        add(group, target, "name ip", "text");
        add(group, target, "sr channel bit", "number", direction === "in" ? "read" : "both");
        if (direction === "out") add(group, target, "vfps vFormat vQuality vCursor");
    }
    add("Commands", "Command.", "Show Restart Shutdown Reset Lock DialogShow.VBANCHAT Preset[0].Recall", "number", "write");
    add("Commands", "Command.", "Save Load Preset[0].Store RecallPreset UpdatePreset", "text", "write");
    add("MacroButtons", "Command.Button[0].", "State StateOnly Trigger Color", "number", "write");
    if (version >= 2) {
        add("Commands", "Command.", "Eject", "number", "write");
        add("Commands", "Command.", "SaveBUSEQ[0] LoadBUSEQ[0]", "text", "write");
    }
    if (version === 3) add("Commands", "Command.", "SaveStripEQ[0] LoadStripEQ[0]", "text", "write");
    return result;
}
