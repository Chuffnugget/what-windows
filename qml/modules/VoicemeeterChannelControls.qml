import QtQuick
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: root
    required property var mixerCard
    readonly property var row: mixerCard.channel
    readonly property var controls: row?.controls || []
    readonly property var switches: controls.filter(item => item.type === "switch" && !item.id.startsWith("mode_"))
    readonly property var modes: controls.filter(item => item.type === "switch" && item.id.startsWith("mode_"))
    readonly property var numbers: controls.filter(item => item.type === "number")
    property bool ready: false
    readonly property string watchChannel: ready && visible && mixerCard.expanded &&
        mixerCard.mixer.connected && mixerCard.mixer.capabilities?.includes("level") &&
        Window.window?.visible && Window.window.visibility !== Window.Minimized ? (row?.id || "") : ""
    property var fastLevel: undefined
    readonly property var level: watchChannel && fastLevel !== undefined ? fastLevel : row?.level
    property var numberNames: []
    property var modeNames: []
    property string numberId: ""
    readonly property var number: numbers.find(item => item.id === numberId) || numbers[0] || null
    spacing: Theme.spaceS

    // Meter or control updates must never replace an open combo box model.
    function refreshNames() {
        if (numbers.length !== numberNames.length || numbers.some((item, i) =>
                item.id !== numberNames[i].id || item.name !== numberNames[i].name))
            numberNames = numbers.map(item => ({id: item.id, name: item.name}));
        if (modes.length !== modeNames.length || modes.some((item, i) => item.id !== modeNames[i].id))
            modeNames = modes.map(item => ({id: item.id, name: item.name.replace(/^Bus mode: /, "")}));
    }
    onNumbersChanged: refreshNames()
    onModesChanged: refreshNames()
    Component.onCompleted: { refreshNames(); ready = true; }
    onWatchChannelChanged: {
        fastLevel = undefined;
        const api = mixerCard?.controller;
        if (api && typeof api.watchVoicemeeterMeter === "function")
            api.watchVoicemeeterMeter(root, watchChannel);
    }
    Connections {
        target: root.mixerCard.controller
        ignoreUnknownSignals: true
        function onVoicemeeterMeterSample(channelId, level) {
            if (channelId === root.watchChannel)
                root.fastLevel = Number.isFinite(level) ? level : null;
        }
    }

    RowLayout {
        visible: typeof root.level === "number" && Number.isFinite(root.level)
        Layout.fillWidth: true
        HintLabel { text: qsTr("Signal") }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 6
            color: Theme.outline
            Rectangle {
                height: parent.height
                width: parent.width * Math.max(0, Math.min(1, (Number(root.level) + 60) / 60)) || 0
                color: root.level >= 0 ? Theme.warning : Theme.accent
            }
        }
        HintLabel {
            objectName: "voicemeeterSignal"
            text: typeof root.level === "number" ? qsTr("%1 dBFS").arg(root.level.toFixed(1)) : ""
            Layout.preferredWidth: 84
            horizontalAlignment: Text.AlignRight
        }
    }
    RowLayout {
        visible: root.modes.length > 0
        Layout.fillWidth: true
        HintLabel { text: qsTr("Bus mode") }
        ChoiceBox {
            Layout.fillWidth: true
            model: root.modeNames
            textRole: "name"
            valueRole: "id"
            currentIndex: {
                const requested = root.mixerCard.displayedRequest;
                return requested.startsWith("mode_") ? root.modes.findIndex(item => item.id === requested)
                                                    : root.modes.findIndex(item => item.value);
            }
            enabled: !root.mixerCard.pending && root.mixerCard.mixer.connected
            Accessible.name: qsTr("Bus mode")
            onActivated: root.mixerCard.submit(currentValue, true)
        }
    }
    Flow {
        Layout.fillWidth: true
        visible: root.switches.length > 0
        enabled: !root.mixerCard.pending && root.mixerCard.mixer.connected
        spacing: Theme.spaceS
        Repeater {
            model: root.switches.length
            OptionCheckBox {
                required property int index
                readonly property var descriptor: root.switches[index]
                objectName: "voicemeeterSwitch_" + (descriptor?.id ?? "")
                text: descriptor?.name ?? ""
                checked: !!descriptor && !!root.mixerCard.shownValue(descriptor.id, descriptor.value)
                nextCheckState: function() { return checkState; }
                onClicked: if (descriptor) root.mixerCard.submit(descriptor.id, !checked)
            }
        }
    }
    GridLayout {
        columns: width < 400 ? 1 : 2
        Layout.fillWidth: true
        visible: !!root.number
        enabled: !root.mixerCard.pending && root.mixerCard.mixer.connected
        ChoiceBox {
            objectName: "voicemeeterSetting"
            Layout.fillWidth: true
            model: root.numberNames
            valueRole: "id"
            textRole: "name"
            currentIndex: root.number ? root.numberNames.findIndex(item => item.id === root.number.id) : -1
            enabled: !slider.pressed
            Accessible.name: qsTr("Channel control")
            onActivated: root.numberId = currentValue
        }
        RowLayout {
            Layout.fillWidth: true
            ValueSlider {
                id: slider
                objectName: "voicemeeterSettingValue"
                Layout.fillWidth: true
                Accessible.name: root.number?.name ?? ""
                from: root.number?.min ?? 0
                to: root.number?.max ?? 1
                stepSize: root.number?.step ?? 1
                live: false
                function apply() {
                    if (!root.number) return;
                    const targetValue = Number(value.toFixed(4));
                    if (Math.abs(targetValue - root.mixerCard.shownValue(root.number.id, root.number.value)) > 0.0001)
                        root.mixerCard.submit(root.number.id, targetValue);
                }
                onMoved: if (!pressed) apply()
                onPressedChanged: if (!pressed) apply()
                Binding {
                    target: slider
                    property: "value"
                    when: !slider.pressed
                    value: root.number ? root.mixerCard.shownValue(root.number.id, root.number.value) : 0
                    restoreMode: Binding.RestoreNone
                }
            }
            HintLabel {
                Layout.preferredWidth: 65
                horizontalAlignment: Text.AlignRight
                text: [Number((slider.pressed ? slider.valueAt(slider.position) : slider.value).toFixed(2)), root.number?.unit].filter(v => v !== undefined && v !== "").join(" ")
            }
        }
    }
}
