import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation
import "../Bindings.js" as Bindings

WidgetScroll {
    id: device
    property var tile: null
    readonly property var commands: tile?.actionRow?.actions || []
    readonly property string target: tile?.actionContext || ""
    property string selectedKey: ""
    onTargetChanged: selectedKey = ""

    // Keep the configured action and grant variants intact even when the PC displays a different entity.
    readonly property var quickIds: {
        switch (tile?.actionRow?.domain) {
        case "media_player": return ["media_previous_track", tile.actionRow.state === "playing" ? "media_pause" : "media_play", "media_next_track"];
        case "cover": return ["open_cover", "stop_cover", "close_cover"];
        case "timer": return ["start", "pause", "cancel"];
        case "vacuum": return ["start", "pause", "return_to_base"];
        default: return [];
        }
    }
    readonly property var quick: quickIds.map(id => commands.find(action => action.id.split(".")[1] === id && !action.fields?.length)).filter(Boolean)
    readonly property var other: Array.from(commands).filter(action => !quick.some(item => Presentation.key(item) === Presentation.key(action)))
    readonly property var chosen: other.find(action => Presentation.key(action) === selectedKey)
        || other.find(action => tile?.descriptor && Bindings.matchesAction(action,tile.actionBinding)) || other[0] || ({})
    readonly property var temperatureField: chosen.id === "climate.set_temperature" && chosen.fields?.length === 1
        && chosen.fields[0].name === "temperature" && chosen.fields[0].type === "number" ? chosen.fields[0] : null
    readonly property var targetTemperature: {
        const reported = tile?.actionRow?.attributes?.temperature;
        return temperatureField && typeof tile?.previewValue === "function" ? tile.previewValue(chosen, "temperature", reported) : reported;
    }
    readonly property bool stepper: !!temperatureField && Presentation.validNumber(targetTemperature)
        && Presentation.validNumber(temperatureField.min) && Presentation.validNumber(temperatureField.max)
        && temperatureField.max > temperatureField.min && Number(temperatureField.step ?? 1) > 0
    readonly property string quickKeys: JSON.stringify(quick.map(Presentation.key))
    function adjustTemperature(direction) {
        if (!stepper || !tile?.canAct) return;
        const field = temperatureField;
        const next = Math.min(field.max, Math.max(field.min, Number(targetTemperature) + direction * Number(field.step ?? 1)));
        tile.run(chosen, {temperature: Number(next.toFixed(4))}, false);
    }
    contentHeight: form.implicitHeight
    ColumnLayout {
        id: form
        width: Math.max(0,device.availableWidth - (device.contentHeight > device.availableHeight ? 10 : 0))
        spacing: Theme.spaceS
        DeviceFace {
            Layout.fillWidth: true
            tile: device.tile
            stateObjectName: "desktopDeviceState"
            showThermostatTarget: !device.stepper || device.tile?.sourceBinding?.entityId !== device.tile?.actionBinding?.entityId || device.tile?.sourceBinding?.installationId !== device.tile?.actionBinding?.installationId
        }
        RowLayout {
            Layout.fillWidth: true
            visible: device.quick.length > 0
            spacing: Theme.spaceXs
            Repeater {
                model: JSON.parse(device.quickKeys)
                ActionButton {
                    required property string modelData
                    readonly property var command: device.quick.find(action => Presentation.key(action) === modelData)
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    compact: true
                    glyph: Presentation.actionIcon(command?.id)
                    text: device.quick.length === 1 ? command?.label || "" : ""
                    Accessible.name: command?.label || ""
                    ToolTip.text: Accessible.name
                    enabled: !!device.tile?.canAct && !!command
                    onClicked: if (enabled) device.tile.run(command, {}, false)
                }
            }
        }
        ChoiceBox {
            Layout.fillWidth: true
            visible: device.other.length > 1
            model: device.other
            textRole: "label"
            currentIndex: device.other.findIndex(action => Presentation.key(action) === Presentation.key(device.chosen))
            enabled: !!device.tile?.canAct
            Accessible.name: qsTr("Device control")
            onActivated: index => device.selectedKey = Presentation.key(device.other[index])
        }
        RowLayout {
            Layout.fillWidth: true
            visible: device.stepper
            PanelLabel { Layout.fillWidth: true; text: qsTr("Setpoint") }
            ActionButton {
                compact: true
                text: "−"
                Accessible.name: qsTr("Lower setpoint")
                enabled: device.tile?.canAct === true && device.stepper && device.targetTemperature > device.temperatureField.min
                onClicked: device.adjustTemperature(-1)
            }
            PanelLabel {
                text: device.stepper ? Presentation.displayNumber(device.tile.actionRow, "temperature", device.targetTemperature) : ""
                font.weight: Font.DemiBold
                color: Theme.ink
            }
            ActionButton {
                compact: true
                text: "+"
                Accessible.name: qsTr("Raise setpoint")
                enabled: device.tile?.canAct === true && device.stepper && device.targetTemperature < device.temperatureField.max
                onClicked: device.adjustTemperature(1)
            }
        }
        ActionButton {
            Layout.fillWidth: true
            visible: !!device.chosen.id && !device.stepper
            compact: true
            glyph: Presentation.actionIcon(device.chosen.id)
            text: device.chosen.label || ""
            enabled: !!device.tile?.canAct && !!device.chosen.id
            onClicked: if (enabled) device.tile.run(device.chosen, {}, true)
        }
    }
}
