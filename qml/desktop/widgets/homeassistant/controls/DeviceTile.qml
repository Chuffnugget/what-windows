import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation
import "../Bindings.js" as Bindings

WidgetScroll {
    id: device
    reserveResizeHandle: !!tile?.inCard
    property var tile: null
    readonly property bool compact: availableHeight < 102
    readonly property bool spacious: availableHeight >= 134 && availableWidth >= 270
    readonly property var commands: tile?.actionRow?.actions || []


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
    readonly property var chosen: other.find(action => tile?.descriptor && Bindings.matchesAction(action, tile.actionBinding)) || other[0] || ({})
    readonly property var temperatureField: chosen.id === "climate.set_temperature" && chosen.fields?.length === 1
        && chosen.fields[0].name === "temperature" && chosen.fields[0].type === "number" ? chosen.fields[0] : null
    readonly property var targetTemperature: {
        const reported = tile?.actionRow?.attributes?.temperature;
        return temperatureField && typeof tile?.previewValue === "function" ? tile.previewValue(chosen, "temperature", reported) : reported;
    }
    readonly property bool stepper: !!temperatureField && Presentation.validNumber(targetTemperature)
        && Presentation.validNumber(temperatureField.min) && Presentation.validNumber(temperatureField.max)
        && temperatureField.max > temperatureField.min && Number(temperatureField.step ?? 1) > 0
    readonly property bool inlineSlider: !!chosen.id && Presentation.typeFor(chosen, tile?.actionRow || {}) === "slider" && !stepper
    // Keep transport controls together. The inverse play/pause action and
    // secondary services stay available in More with their original grants.
    readonly property bool useMenu: quick.length > 0 && !inlineSlider && !stepper
    readonly property var alternatives: useMenu ? other : other.filter(action => Presentation.key(action) !== Presentation.key(chosen))
    // Keep the open menu stable when a state update only replaces the action objects.
    readonly property string alternativesModel: JSON.stringify(alternatives.map(action => ({key: Presentation.key(action), label: action.label})))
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
        spacing: device.compact ? 2 : device.spacious ? Theme.spaceL : Theme.spaceS
        y: Math.max(0, (device.availableHeight - implicitHeight) / 2)
        RowLayout {
            Layout.fillWidth: true
            DeviceFace {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                tile: device.tile
                stateObjectName: "desktopDeviceState"
                compact: device.compact
                spacious: device.spacious
                showThermostatTarget: !device.stepper || !device.tile?.editsDisplayedState
                showDeviceLevel: !device.inlineSlider || !device.tile?.editsDisplayedState
            }
            ChoiceBox {
                id: moreControls
                objectName: "desktopAdditionalControls"
                readonly property bool iconOnly: form.width < 260
                Layout.preferredWidth: iconOnly ? Theme.controlHeight : 80
                leftPadding: iconOnly ? 0 : Theme.spaceM
                rightPadding: iconOnly ? 0 : 28
                implicitHeight: Theme.compactHeight
                visible: device.alternatives.length > 0
                model: JSON.parse(device.alternativesModel)
                currentIndex: -1
                textRole: "label"
                displayText: iconOnly ? "" : qsTr("More")
                Accessible.name: qsTr("More controls · %1").arg(device.tile?.actionTargetName || device.tile?.entityName || "")
                ToolTip.text: Accessible.name
                ToolTip.visible: iconOnly && (hovered || visualFocus)
                ToolTip.delay: Theme.toolTipDelay
                enabled: !!device.tile?.canAct
                popup.width: Math.min(230, form.width)
                popup.x: moreControls.width - moreControls.popup.width
                onActivated: index => {
                    const key = model[index]?.key;
                    const action = device.alternatives.find(candidate => Presentation.key(candidate) === key);
                    if (enabled && action) device.tile.run(action, {}, true);
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: device.quick.length > 0
            Layout.maximumWidth: Math.min(form.width, device.quick.length * (device.spacious ? 84 : 68))
            Layout.alignment: Qt.AlignLeft
            spacing: Theme.spaceXs
            Repeater {
                model: JSON.parse(device.quickKeys)
                ActionButton {
                    required property string modelData
                    readonly property var command: device.quick.find(action => Presentation.key(action) === modelData)
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    compact: !device.spacious
                    primary: !!command && ["media_player.media_pause", "media_player.media_play"].includes(command.id)
                    glyph: Presentation.actionIcon(command?.id)
                    text: device.quick.length === 1 ? command?.label || "" : ""
                    Accessible.name: command?.label || ""
                    ToolTip.text: Accessible.name
                    enabled: !!device.tile?.canAct && !!command
                    onClicked: if (enabled) device.tile.run(command, {}, false)
                }
            }
        }
        EntityActionControl {
            Layout.fillWidth: true
            useActionTarget: true
            visible: device.inlineSlider
            tile: device.tile
            action: device.inlineSlider ? device.chosen : ({})
        }
        RowLayout {
            Layout.fillWidth: true
            visible: device.stepper
            PanelLabel { Layout.fillWidth: true; text: qsTr("Target"); elide: Text.ElideRight; maximumLineCount: 1 }
            ActionButton {
                compact: true
                text: "−"
                Accessible.name: qsTr("Lower setpoint")
                enabled: device.tile?.canAct === true && device.stepper && device.targetTemperature > device.temperatureField.min
                onClicked: device.adjustTemperature(-1)
            }
            PanelLabel {
                font.pixelSize: device.compact ? Theme.fontCard : Theme.fontSection
                font.features: ({"tnum": 1})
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
            Layout.alignment: Qt.AlignLeft
            Layout.maximumWidth: form.width
            visible: !device.useMenu && !!device.chosen.id && !device.stepper && !device.inlineSlider
            compact: true
            glyph: Presentation.actionIcon(device.chosen.id)
            text: device.chosen.label || ""
            enabled: !!device.tile?.canAct && !!device.chosen.id
            onClicked: if (enabled) device.tile.run(device.chosen, {}, true)
        }
    }
}
