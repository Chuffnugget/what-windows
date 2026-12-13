import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "VoicemeeterOperations.js" as Operations
import "VoicemeeterParameters.js" as Parameters

ColumnLayout {
    id: tools
    required property var controller
    required property var mixer
    required property var channel
    readonly property var catalog: Operations.catalog()
    // Stable across meter samples and mixer reads.
    readonly property string available: (mixer.capabilities || []).join(" ")
    readonly property bool connected: mixer.connected === true
    readonly property var actions: catalog.filter(item => available.split(" ").includes(item.id)
        && (connected || item.id === "launch" || item.id === "devices") && (!item.id.startsWith("custom_") || edition === "Potato"))
    property string chosenOp: ""
    readonly property var action: actions.find(item => item.id === chosenOp) || actions[0] || null
    readonly property string op: action?.id || ""
    readonly property string edition: mixer.edition || ""
    readonly property string channelId: channel?.id || ""
    property var entries: ({})
    readonly property var argumentsToSend: Operations.argumentsFor(action, entries)
    property string pendingId: ""
    property string pendingOp: ""
    property int sequence: 0
    property string resultText: ""
    property bool failed: false
    property var devices: []
    readonly property bool parameterOperation: op === "get" || op === "set"
    readonly property bool textWrite: available.split(" ").includes("set_string")
    readonly property var presets: parameterOperation ? Parameters.presets(edition, channelId).filter(item =>
        (item.access === "both" || item.access === (op === "get" ? "read" : "write")) &&
        (op === "get" || textWrite || item.kind !== "text")) : []
    readonly property var groups: Array.from(new Set(presets.map(item => item.group)))
    property string group: ""
    readonly property var groupPresets: presets.filter(item => item.group === group)
    readonly property var deviceChoices: devices.map(item => ({
        name: qsTr("%1 · %2 · %3").arg(item.direction === "input" ? qsTr("Input") : qsTr("Output"))
                    .arg(deviceDrivers[item.type] || qsTr("Unknown driver")).arg(item.name),
        value: item
    }))
    readonly property var deviceDrivers: ({1: "MME", 3: "WDM", 4: "KS", 5: "ASIO"})
    spacing: Theme.spaceM
    onOpChanged: {
        entries = {};
        group = "";
        resultText = "";
        devices = [];
    }
    function devicePath(device) {
        // ASIO inputs are patched from A1; only A1 takes an ASIO output driver.
        const parts = /^(strip|bus)_(\d+)$/.exec(channelId);
        const physical = edition === "Potato" ? 5 : edition === "Banana" ? 3 : 2;
        if (!parts || !device || !deviceDrivers[device.type] || (device.type === 5 && channelId !== "bus_0")
                || Number(parts[2]) >= (parts[1] === "bus" && edition === "Standard" ? 1 : physical))
            return "";
        const direction = parts[1] === "bus" ? "output" : "input";
        return device.direction === direction ? (direction === "input" ? "Strip" : "Bus") + "[" + parts[2] + "].device." + deviceDrivers[device.type].toLowerCase() : "";
    }
    function change(key, value) {
        if (entries[key] === value) return;
        const updated = Object.assign({}, entries);
        updated[key] = value;
        entries = updated;
    }
    function applyPreset(index) {
        const preset = groupPresets[index];
        if (preset) entries = Object.assign({}, entries, {name: preset.name, kind: preset.kind});
    }
    function run(args) {
        if (!args || pendingId) return;
        resultText = "";
        failed = false;
        pendingOp = args.op;
        pendingId = "mixer-" + Date.now() + "-" + (++sequence);
        controller.voicemeeterCommand(Object.assign({}, args, {request_id: pendingId}));
    }
    Connections {
        target: tools.controller
        function onLocalVoicemeeterResult(requestId, ok, result, error) {
            if (requestId !== tools.pendingId || !tools.pendingId) return;
            const op = tools.pendingOp;
            tools.pendingId = "";
            tools.failed = !ok;
            if (op === "devices") tools.devices = ok && result ? Array.from(result) : [];
            tools.resultText = ok ? Operations.displayResult(op, result) : error;
        }
    }

    ChoiceBox {
        objectName: "voicemeeterOperation"
        Layout.fillWidth: true
        model: tools.actions
        textRole: "name"
        valueRole: "id"
        currentIndex: tools.actions.findIndex(item => item.id === tools.op)
        enabled: !tools.pendingId
        Accessible.name: qsTr("Mixer operation")
        onActivated: tools.chosenOp = currentValue
    }
    RowLayout {
        Layout.fillWidth: true
        visible: tools.parameterOperation && tools.groups.length > 0
        ChoiceBox {
            objectName: "voicemeeterPresetGroup"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            model: tools.groups
            currentIndex: tools.groups.indexOf(tools.group)
            displayText: currentIndex < 0 ? qsTr("Browse parameters") : currentText
            Accessible.name: qsTr("Parameter group")
            onActivated: tools.group = currentText
        }
        ChoiceBox {
            objectName: "voicemeeterPreset"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            model: tools.groupPresets
            textRole: "label"
            currentIndex: tools.groupPresets.findIndex(item => item.name === tools.entries.name)
            displayText: currentIndex < 0 ? qsTr("Choose a parameter") : currentText
            enabled: tools.groupPresets.length > 0
            Accessible.name: qsTr("Parameter preset")
            onActivated: index => tools.applyPreset(index)
        }
    }
    Repeater {
        model: tools.action?.fields || []
        ColumnLayout {
            id: field
            required property var modelData
            readonly property string key: modelData.key
            readonly property var entry: tools.entries[key] ?? modelData.initial
            Layout.fillWidth: true
            spacing: Theme.spaceXs
            visible: key === "colour" ? tools.entries.mode === 4 : key === "pressed" ? tools.entries.mode !== 4 : true
            enabled: !tools.pendingId
            HintLabel { text: field.modelData.label }
            Loader {
                Layout.fillWidth: true
                sourceComponent: field.modelData.type === "choice" ? choices
                    : field.modelData.type === "integer" ? integer
                    : field.modelData.type === "multiline" ? multiline : input
            }
            Component {
                id: choices
                ChoiceBox {
                    objectName: "voicemeeterTool_" + field.key
                    model: field.key === "kind" && tools.op === "set" && !tools.textWrite
                        ? [field.modelData.labels[0]] : field.modelData.labels
                    currentIndex: field.modelData.values.indexOf(field.entry)
                    Accessible.name: field.modelData.label
                    onActivated: index => tools.change(field.key, field.modelData.values[index])
                }
            }
            Component {
                id: integer
                NumberInput {
                    objectName: "voicemeeterTool_" + field.key
                    unit: ""
                    from: field.modelData.min
                    to: field.modelData.max
                    value: field.entry
                    Accessible.name: field.modelData.label
                    onValueModified: tools.change(field.key, value)
                }
            }
            Component {
                id: input
                InputField {
                    objectName: "voicemeeterTool_" + field.key
                    text: String(field.entry)
                    placeholderText: field.modelData.hint || ""
                    maximumLength: field.key === "bytes" ? 12287 : field.key === "label" ? 32
                                   : field.key === "value" && tools.entries.kind === "text" ? 511 : 8192
                    Accessible.name: field.modelData.label
                    onTextEdited: tools.change(field.key, text)
                }
            }
            Component {
                id: multiline
                ScrollView {
                    implicitHeight: 116
                    contentWidth: availableWidth
                    clip: true
                    TextArea {
                        objectName: "voicemeeterTool_" + field.key
                        text: String(field.entry)
                        color: Theme.ink
                        placeholderText: field.modelData.hint
                        placeholderTextColor: Theme.muted
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        Accessible.name: field.modelData.label
                        background: Rectangle { color: Theme.field; border.color: Theme.outline }
                        onTextEdited: tools.change(field.key, text)
                    }
                }
            }
        }
    }
    ActionButton {
        objectName: "voicemeeterRunTool"
        text: tools.action?.button || ""
        visible: !!tools.action
        enabled: !!tools.argumentsToSend && !tools.pendingId
        onClicked: tools.run(tools.argumentsToSend)
    }
    HintLabel {
        objectName: "voicemeeterToolResult"
        visible: text.length > 0
        Layout.fillWidth: true
        wrapMode: Text.WrapAnywhere
        text: tools.resultText
        color: tools.failed ? Theme.warning : Theme.ink
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: tools.op === "devices" && tools.devices.length > 0
        ChoiceBox {
            id: deviceChoice
            objectName: "voicemeeterDevice"
            Layout.fillWidth: true
            visible: tools.deviceChoices.length > 0
            model: tools.deviceChoices
            textRole: "name"
            Accessible.name: qsTr("Audio device")
        }
        HintLabel {
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            text: assign.device?.hardware_id || ""
            visible: text.length > 0
        }
        ActionButton {
            id: assign
            readonly property var device: tools.deviceChoices[deviceChoice.currentIndex]?.value
            readonly property string path: tools.devicePath(device)
            objectName: "voicemeeterAssignDevice"
            visible: !!tools.channel && tools.available.split(" ").includes("set_string")
            text: qsTr("Assign to %1").arg(tools.channel?.name || "")
            enabled: !!path && !tools.pendingId
            ToolTip.text: qsTr("Choose a device compatible with the selected hardware strip or bus.")
            onClicked: tools.run({op: "set", kind: "text", name: path, value: device.name})
        }
    }
}
