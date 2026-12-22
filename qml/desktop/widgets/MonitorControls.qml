pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "homeassistant/controls"

ColumnLayout {
    id: panel
    required property var displayState
    required property string monitorId
    property bool showName: false
    property bool showStatus: true
    readonly property var monitor: displayState.monitors?.find(row => row.id === monitorId)
    readonly property var ddc: monitor?.ddc ?? ({})
    readonly property bool connected: !!monitorId && displayState.enabled === true && displayState.available === true
                                      && displayState.ddc_enabled === true && monitor?.enabled === true
    readonly property bool ready: connected && visible && enabled && !displayState.busy && !displayState.pending
                                  && !displayState.ddc_busy
    // Keep the input menu stable through unrelated state notifications.
    readonly property string inputKey: JSON.stringify([monitorId, ddc.input, ddc.inputs ?? []])
    readonly property var inputs: JSON.parse(inputKey)[2]
    readonly property bool hasInputs: Number.isInteger(ddc.input) && inputs.length > 1
    property var proposed: null
    signal requested(var args)
    spacing: Theme.spaceS

    onInputKeyChanged: proposed = null
    onReadyChanged: if (!ready) proposed = null

    function submit(feature, value) {
        if (!ready || !Number.isInteger(value) || value === ddc[feature]) return;
        if (feature === "input") {
            if (!hasInputs || !inputs.some(option => option.value === value)) return;
        } else if (!Number.isInteger(ddc[feature]) || value < 0 || value > 100) return;
        requested({operation: "ddc", monitor: monitorId, feature, value});
    }

    Label {
        visible: panel.showName
        Layout.fillWidth: true
        text: panel.monitor?.name ?? ""
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.pixelSize: Theme.fontCard
        font.weight: Font.DemiBold
        color: Theme.ink
    }

    component Level: RowLayout {
        id: level
        required property string feature
        required property string label
        readonly property var reading: panel.ddc[feature]
        visible: panel.connected && Number.isInteger(reading)
        Layout.fillWidth: true
        spacing: Theme.spaceS
        Label {
            Layout.preferredWidth: 72
            text: level.label
            font.pixelSize: Theme.fontBody
            color: Theme.secondary
        }
        LightLevelSlider {
            id: slider
            objectName: "ddc_" + level.feature + "_" + panel.monitorId
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            enabled: panel.ready && level.visible
            from: 0
            to: 100
            stepSize: 1
            wheelEnabled: false
            reading: level.reading ?? 0
            targetKey: panel.monitorId
            Accessible.name: qsTr("%1 · %2").arg(panel.monitor?.name ?? "").arg(level.label)
            onCommitted: value => panel.submit(level.feature, Math.round(value))
        }
        Label {
            Layout.preferredWidth: 40
            text: Math.round(slider.value) + "%"
            horizontalAlignment: Text.AlignRight
            font.pixelSize: Theme.fontBody
            color: slider.pressed ? Theme.accent : Theme.ink
        }
    }
    Level { feature: "brightness"; label: qsTr("Brightness") }
    Level { feature: "contrast"; label: qsTr("Contrast") }

    RowLayout {
        visible: panel.connected && panel.hasInputs
        Layout.fillWidth: true
        spacing: Theme.spaceS
        Label {
            Layout.preferredWidth: 72
            text: qsTr("Input")
            font.pixelSize: Theme.fontBody
            color: Theme.secondary
        }
        ChoiceBox {
            objectName: "ddc_input_" + panel.monitorId
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            enabled: panel.ready
            model: panel.inputs
            textRole: "label"
            valueRole: "value"
            currentIndex: panel.inputs.findIndex(option => option.value === panel.ddc.input)
            onModelChanged: if (popup?.visible) popup.close()
            Accessible.name: qsTr("%1 · Input source").arg(panel.monitor?.name ?? "")
            onActivated: index => {
                const selection = panel.inputs[index];
                panel.proposed = panel.ready && selection && selection.value !== panel.ddc.input ? selection : null;
                currentIndex = Qt.binding(() => panel.inputs.findIndex(option => option.value === panel.ddc.input));
            }
        }
    }
    ColumnLayout {
        visible: !!panel.proposed
        Layout.fillWidth: true
        spacing: Theme.spaceXs
        Label {
            Layout.fillWidth: true
            text: qsTr("Switch %1 to %2? You may need its buttons to switch back.")
                .arg(panel.monitor?.name ?? "").arg(panel.proposed?.label ?? "")
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.Wrap
            color: Theme.warning
        }
        RowLayout {
            ActionButton {
                objectName: "ddcConfirmInput"
                text: qsTr("Switch input")
                compact: true
                onClicked: {
                    const next = panel.proposed;
                    panel.proposed = null;
                    if (next) panel.submit("input", next.value);
                }
            }
            QuietButton {
                objectName: "ddcCancelInput"
                text: qsTr("Cancel")
                compact: true
                onClicked: panel.proposed = null
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: !!text
        text: !panel.displayState.enabled || !panel.displayState.ddc_enabled
            ? qsTr("Enable Displays and DDC/CI in Modules → Windows → Displays.")
            : !panel.monitorId ? qsTr("Choose the monitor to control on this PC.")
            : !panel.connected ? qsTr("Waiting for this monitor to reconnect.")
            : !Number.isInteger(panel.ddc.brightness) && !Number.isInteger(panel.ddc.contrast) && !panel.hasInputs
                ? qsTr("No controls reported. Check DDC/CI in the monitor menu.")
            : panel.showStatus ? panel.displayState.ddc_status || "" : ""
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: Theme.fontCaption
    }
}
