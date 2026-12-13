import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ModuleCard {
    id: card
    moduleKey: "voicemeeter"
    heading: "Voicemeeter"
    keywords: "voicemeeter vb-audio mixer banana potato audio strips buses gain mute level routing solo eq equalizer device midi macrobuttons scripts callback"
    summary: mixer.connected ? [mixer.edition, mixer.version].filter(Boolean).join(" · ")
                             : mixer.enabled ? mixer.status : "Input strips and output buses"
    readonly property var mixer: controller.voicemeeter
    readonly property var channels: mixer.channels || []
    property string selectedId: ""
    readonly property var channel: channels.find(row => row.id === selectedId) || channels[0] || null
    property string pending: ""
    property string message: ""
    property var requestedValue: null
    property string requestedChannel: ""
    property string awaitingReadback: ""
    readonly property string channelId: channel?.id || ""
    readonly property string displayedRequest: requestedChannel === channelId ? pending || awaitingReadback : ""
    property var channelChoices: []
    function refreshChannels() {
        if (channels.length !== channelChoices.length || channels.some((row, i) =>
                row.id !== channelChoices[i].id || row.name !== channelChoices[i].name))
            channelChoices = channels.map(row => ({id: row.id, name: row.name}));
        settleReadback();
    }
    function actualValue(row, parameter) {
        if (parameter === "gain") return row.gain;
        if (parameter === "mute") return row.muted;
        return row.controls?.find(item => item.id === parameter)?.value;
    }
    function shownValue(parameter, actual) {
        return displayedRequest === parameter ? requestedValue : actual;
    }

    function settleReadback() {
        const actual = channels.find(row => row.id === requestedChannel);
        if (!awaitingReadback) return;
        const value = actual ? actualValue(actual, awaitingReadback) : undefined;
        if (!actual || value === requestedValue || (typeof value === "number"
               && typeof requestedValue === "number" && Math.abs(value - requestedValue) < 0.0001)) {
            awaitingReadback = "";
            readbackTimer.stop();
        }
    }
    onChannelsChanged: refreshChannels()
    Component.onCompleted: refreshChannels()
    Timer {
        id: readbackTimer
        interval: 2000
        onTriggered: card.awaitingReadback = ""
    }

    function submit(parameter, value) {
        if (!channel || pending || !mixer.connected) return;
        message = "";
        readbackTimer.stop();
        awaitingReadback = "";
        requestedChannel = channel.id;
        requestedValue = value;
        pending = parameter;
        controller.voicemeeterCommand({channel: channel.id, parameter, value});
    }
    onChannelIdChanged: if (requestedChannel !== channelId) {
        pending = "";
        awaitingReadback = "";
        message = "";
    }
    Connections {
        target: card.controller
        function onLocalVoicemeeterFinished(channel, parameter, ok, message) {
            if (channel !== card.requestedChannel || card.pending !== parameter) return;
            card.awaitingReadback = ok ? parameter : "";
            card.pending = "";
            card.message = ok ? "" : message;
            card.settleReadback();
            if (card.awaitingReadback) readbackTimer.restart();
        }
    }

    HintLabel {
        visible: !card.mixer.connected
        text: card.mixer.status || "Open Voicemeeter on this PC to read the mixer."
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }
    ChoiceBox {
        id: selector
        objectName: "voicemeeterChannel"
        Layout.fillWidth: true
        visible: !!card.channel
        enabled: !card.pending && !gain.pressed
        model: card.channelChoices
        textRole: "name"
        valueRole: "id"
        currentIndex: card.channel ? card.channels.findIndex(row => row.id === card.channel.id) : -1
        Accessible.name: "Voicemeeter input strip or output bus"
        onActivated: { card.selectedId = currentValue; card.message = ""; }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: !!card.channel
        enabled: !card.pending && card.mixer.connected
        HintLabel { text: "Gain" }
        ValueSlider {
            id: gain
            objectName: "voicemeeterGain"
            Layout.fillWidth: true
            from: -60
            to: 12
            stepSize: 0.1
            live: false
            Accessible.name: selector.currentText + " gain"
            ToolTip.text: "Change gain in decibels."
            function applyValue() {
                const target = Math.round(value * 10) / 10;
                const current = card.shownValue("gain", card.channel?.gain);
                if (current !== undefined && Math.abs(target - current) >= 0.05) card.submit("gain", target);
            }
            onMoved: if (!pressed) applyValue()
            onPressedChanged: if (!pressed) applyValue()
            Binding {
                target: gain
                property: "value"
                when: !gain.pressed
                value: card.shownValue("gain", card.channel?.gain ?? 0)
                restoreMode: Binding.RestoreNone
            }
        }
        HintLabel {
            text: (gain.pressed ? gain.from + gain.position * (gain.to - gain.from) : gain.value).toFixed(1) + " dB"
            horizontalAlignment: Text.AlignRight
            Layout.preferredWidth: 62
        }
        OptionCheckBox {
            objectName: "voicemeeterMute"
            text: "Mute"
            checked: card.shownValue("mute", card.channel?.muted === true)
            nextCheckState: function() { return checkState; }
            onClicked: card.submit("mute", !checked)
        }
    }
    VoicemeeterChannelControls {
        mixerCard: card
        Layout.fillWidth: true
        visible: !!card.channel
    }
    HintLabel {
        visible: !!card.message
        text: card.message
        color: Theme.warning
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }
    PermissionOption {
        text: "Allow Home Assistant Control"
        help: "Let authorised Home Assistant installations operate the controls reported for each mixer channel."
        checked: card.mixer.control_enabled === true
        onToggled: allowed => card.controller.saveVoicemeeter(true, allowed, card.mixer.cloud === true)
    }
    PermissionOption {
        text: "Allow Voicemeeter over Cloud Connections"
        help: "Share selected mixer readings over cloud connections. Mixer commands also require Home Assistant control."
        badgeText: "Cloud Home Assistant"
        access: PermissionBadge.Cloud
        checked: card.mixer.cloud === true
        effective: checked && enabled
        onToggled: allowed => card.controller.saveVoicemeeter(true, card.mixer.control_enabled === true, allowed)
    }
    ModuleSection {
        id: toolsSection
        objectName: "voicemeeterToolsSection"
        title: qsTr("Mixer tools")
        detail: qsTr("Devices, parameters, MIDI, MacroButtons and audio processing")
        showToggle: false
        visible: !!card.mixer.capabilities?.length
        Loader {
            Layout.fillWidth: true
            active: card.expanded && toolsSection.contentExpanded && toolsSection.visible
            sourceComponent: VoicemeeterTools {
                controller: card.controller
                mixer: card.mixer
                channel: card.channel
            }
        }
    }
}
