.pragma library

function choice(key, label, labels, values) {
    return {key, label, type: "choice", labels, values, initial: values[0]};
}
function integer(key, label, min, max, initial) {
    return {key, label, type: "integer", min, max, initial: initial ?? min};
}
function field(key, label, hint, type) {
    return {key, label, hint, type: type || "text", initial: ""};
}

function catalog() {
    const parameter = field("name", qsTr("Parameter name"), "Strip[0].Gain");
    const kind = choice("kind", qsTr("Value type"), [qsTr("Number"), qsTr("Text")], ["number", "text"]);
    const macro = integer("index", qsTr("MacroButton index"), 0, 79);
    const mode = choice("mode", qsTr("Button property"),
        [qsTr("Press or release"), qsTr("Displayed state"), qsTr("Trigger"), qsTr("Colour")], [0, 2, 3, 4]);
    return [
        {id: "get", name: qsTr("Read a mixer parameter"), fields: [parameter, kind], button: qsTr("Read")},
        {id: "set", name: qsTr("Write a mixer parameter"), fields: [parameter, kind, field("value", qsTr("Value"), "")], button: qsTr("Apply")},
        {id: "devices", name: qsTr("Audio devices"), fields: [], button: qsTr("Find devices")},
        {id: "macro_get", name: qsTr("Read a MacroButton"), fields: [macro, mode], button: qsTr("Read button")},
        {id: "macro_set", name: qsTr("Set a MacroButton"), fields: [macro, mode,
            choice("pressed", qsTr("State"), [qsTr("Released"), qsTr("Pressed")], [false, true]),
            integer("colour", qsTr("Colour index"), 0, 8)], button: qsTr("Apply")},
        {id: "macro_dirty", name: qsTr("Check for MacroButton changes"), fields: [], button: qsTr("Check")},
        {id: "level", name: qsTr("Read a meter channel"), fields: [
            choice("type", qsTr("Meter"), [qsTr("Input before fader"), qsTr("Input after fader"),
                qsTr("Input after mute"), qsTr("Output")], [0, 1, 2, 3]),
            integer("index", qsTr("Audio channel index"), 0, 63)], button: qsTr("Read level")},
        {id: "script", name: qsTr("Run a parameter script"), fields: [
            field("text", qsTr("Voicemeeter parameter assignments"), "Strip[0].Gain = -6;", "multiline")], button: qsTr("Run script")},
        {id: "midi", name: qsTr("Read MIDI messages"), fields: [], button: qsTr("Read messages")},
        {id: "midi_send", name: qsTr("Send a MIDI message"), fields: [
            field("bytes", qsTr("Hexadecimal bytes"), "90 3C 7F")], button: qsTr("Send message")},
        {id: "audio_start", name: qsTr("Start audio processing"), fields: [
            choice("mode", qsTr("Audio stages"), [qsTr("Input"), qsTr("Output"), qsTr("Main"),
                qsTr("Input and output"), qsTr("Input and main"), qsTr("Output and main"), qsTr("All three stages")],
                ["input", "output", "main", "input_output", "input_main", "output_main", "all"])],
            button: qsTr("Start processing")},
        {id: "audio_gain", name: qsTr("Set processing gain"), fields: [
            Object.assign(field("value", qsTr("Gain per selected stage (dB)"), "0"), {type: "number", min: -60, max: 12})], button: qsTr("Set gain")},
        {id: "audio_status", name: qsTr("Audio processing status"), fields: [], button: qsTr("Read status")},
        {id: "audio_stop", name: qsTr("Stop audio processing"), fields: [], button: qsTr("Stop processing")},
        {id: "custom_button", name: qsTr("Configure a mixer custom button"), fields: [
            integer("index", qsTr("Button index"), 0, 1),
            choice("type", qsTr("Button behaviour"), [qsTr("Momentary"), qsTr("Toggle"), qsTr("Indicator"), qsTr("Remove")], [1, 2, 0, -1]),
            choice("state", qsTr("Initial state"), [qsTr("Keep current"), qsTr("Released"), qsTr("Pressed")], [-1, 0, 1]),
            field("label", qsTr("Button label"), "")], button: qsTr("Apply")},
        {id: "custom_events", name: qsTr("Read mixer button presses"), fields: [], button: qsTr("Read presses")},
        {id: "launch", name: qsTr("Open a VB-Audio application"), fields: [
            choice("type", qsTr("Application"), ["Voicemeeter Standard", "Voicemeeter Banana", "Voicemeeter Potato",
                "Voicemeeter Standard x64", "Voicemeeter Banana x64", "Voicemeeter Potato x64", "VBDeviceCheck",
                "MacroButtons", "Streamer View", "BUS Matrix 8", "BUS GEQ 15", "VBAN to MIDI",
                "VB-CABLE Control Panel", "VM AUX Control Panel", "VAIO3 Control Panel", "Voicemeeter VAIO Control Panel"],
                [1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14, 15, 20, 21, 22, 23])], button: qsTr("Open application")}
    ];
}

function argumentsFor(action, values) {
    if (!action) return null;
    const args = {op: action.id};
    for (const spec of action.fields) args[spec.key] = values[spec.key] ?? spec.initial;
    if (args.name !== undefined) {
        args.name = args.name.trim();
        if (!args.name) return null;
    }
    if ((args.op === "set" && args.kind === "number") || args.op === "audio_gain") {
        if (!String(args.value).trim()) return null;
        args.value = Number(args.value);
        if (!Number.isFinite(args.value) || (args.op === "audio_gain" && (args.value < -60 || args.value > 12))) return null;
    }
    if (args.op === "macro_set") {
        args.value = args.mode === 4 ? args.colour : args.pressed;
        delete args.colour;
        delete args.pressed;
    }
    if (args.op === "script" && (!args.text.trim() || args.text.length > 24574)) return null;
    if (args.op === "midi_send") {
        const bytes = args.bytes.trim().split(/\s+/);
        if (bytes.length > 4096 || bytes.some(token => !/^[0-9a-f]{2}$/i.test(token))) return null;
        args.bytes = bytes.map(token => parseInt(token, 16));
    }
    return args;
}

function displayResult(op, value) {
    if (value === null || value === undefined) return qsTr("Done");
    if (op === "midi" && typeof value.length === "number")
        return value.length ? Array.from(value, b => b.toString(16).toUpperCase().padStart(2, "0")).join(" ") : qsTr("No MIDI messages");
    if (op === "level" && typeof value === "number")
        return value > 0 ? qsTr("%1 dBFS").arg((20 * Math.log10(value)).toFixed(1)) : qsTr("Silence");
    if (op === "devices" && typeof value.length === "number") return qsTr("%1 devices found").arg(value.length);
    if (op === "audio_status" && typeof value === "object") {
        if (!value.registered) return qsTr("Audio processing is stopped.");
        const lines = [value.streaming ? qsTr("Streaming") : qsTr("Waiting for audio"),
            qsTr("%1 Hz · %2 samples per frame").arg(value.sample_rate).arg(value.samples_per_frame),
            qsTr("%1 inputs · %2 outputs · %3 buffers").arg(value.inputs).arg(value.outputs).arg(value.buffers),
            qsTr("Gain per selected stage: %1 dB").arg(value.gain_db)];
        if (value.restart_required) lines.push(qsTr("The audio format changed. Stop and restart processing."));
        return lines.join("\n");
    }
    if (op === "custom_events" && value.events) {
        const lines = value.events.map(event => event.state ? qsTr("Button %1 pressed").arg(event.index) : qsTr("Button %1 released").arg(event.index));
        if (value.dropped) lines.push(qsTr("%1 earlier events dropped").arg(value.dropped));
        return lines.join("\n") || qsTr("No button presses");
    }
    if (typeof value === "object") return JSON.stringify(value, null, 2);
    return String(value);
}
