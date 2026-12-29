import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Qt.labs.platform as Platform
import ".."
import "../../../controls"

Column {
    id: light
    property var tile: null
    readonly property var row: tile ? tile.displayRow : ({})
    readonly property var actions: tile ? tile.actionRow.actions || [] : []
    readonly property var turnOn: actions.find(action => action.id === "light.turn_on")
    readonly property var fields: turnOn ? turnOn.fields || [] : []
    readonly property var dimmer: fields.find(field => field.name === "brightness_pct" && field.type === "number")
    readonly property var temperature: fields.find(field => field.name === "color_temp_kelvin" && field.type === "number" && field.max > field.min)
    readonly property bool colourField: fields.some(field => field.name === "rgb_color" && field.type === "color")
    readonly property var effect: actions.find(action => action.id === "light.set_effect")?.fields?.find(field => field.name === "effect" && field.type === "select" && field.options?.length)
    readonly property var intent: tile?.lightIntent
    readonly property bool on: (intent?.state ?? row.state) === "on"
    readonly property bool known: !!tile && tile.hasReading && (row.state === "on" || row.state === "off")
    readonly property var attrs: row.attributes || ({})
    readonly property var reportedModes: attrs.supported_color_modes
    readonly property bool declaredModes: reportedModes != null && typeof reportedModes !== "string" && typeof reportedModes.length === "number"
    readonly property var layoutFeatures: {
        const modes = declaredModes ? Array.from(reportedModes) : [attrs.color_mode];
        const descriptors = [...(row.capabilities || []), ...(row.actions || [])];
        const hasField = name => descriptors.some(action => action.id === "light.turn_on" && (action.fields || []).some(field => field.name === name));
        // HA also reports converted RGB readings for white-only lights.
        const rgb = modes.some(mode => ["hs", "xy", "rgb", "rgbw", "rgbww"].includes(mode))
                || (!declaredModes && hasField("rgb_color"));
        return {
            colour: rgb,
            brightness: rgb || modes.some(mode => ["brightness", "color_temp", "white"].includes(mode))
                || (!declaredModes && (typeof attrs.brightness === "number" || hasField("brightness_pct"))),
            temperature: modes.includes("color_temp") || (!declaredModes && (attrs.max_color_temp_kelvin > attrs.min_color_temp_kelvin
                || typeof attrs.color_temp_kelvin === "number" || hasField("color_temp_kelvin"))),
            effects: effects.length > 0 || !!(attrs.supported_features & 4)
        };
    }
    // Some lights omit capability metadata when off. Retain their layout, while each control
    // still requires the current action grant before it can send anything.
    property var previousLayout: null
    readonly property string layoutKey: JSON.stringify([targetKey, row.registry_id || row.entity_id])
    readonly property var offLayout: row.state === "off" && !declaredModes && previousLayout?.key === layoutKey ? previousLayout.features : null
    onLayoutFeaturesChanged: {
        if (row.domain === "light" && row.available === true && (declaredModes || row.state === "on"))
            previousLayout = {key: layoutKey, features: layoutFeatures};
    }
    readonly property var presentation: tile?.widgetSettings?.presentation || ({})
    readonly property bool expanded: !presentation.collapsible_controls || on
    readonly property bool colour: expanded && presentation.show_color_control !== false
        && (layoutFeatures.colour || !!offLayout?.colour)
    readonly property bool supportsBrightness: expanded && presentation.show_brightness_control !== false
        && (layoutFeatures.brightness || !!offLayout?.brightness)
    readonly property bool supportsTemperature: expanded && presentation.show_color_temp_control !== false
        && (layoutFeatures.temperature || !!offLayout?.temperature)
    readonly property string effectChoices: JSON.stringify(typeof attrs.supported_features === "number" && !(attrs.supported_features & 4)
        ? [] : effect?.options || attrs.effect_list || [])
    readonly property var effects: JSON.parse(effectChoices)
    readonly property bool hasOptions: supportsTemperature || effects.length > 0
    readonly property var rgb: intent?.rgb_color ?? attrs.rgb_color
    readonly property color lampColour: presentation.use_light_color !== false && rgb && rgb.length === 3
        ? Qt.rgba(rgb[0] / 255, rgb[1] / 255, rgb[2] / 255, 1) : Theme.lamp
    readonly property real lampLuma: 0.2126 * lampColour.r + 0.7152 * lampColour.g + 0.0722 * lampColour.b
    readonly property real percent: on ? intent?.brightness_pct ?? (typeof attrs.brightness === "number" ? Math.round(attrs.brightness * 100 / 255) : 0) : 0
    readonly property bool levelKnown: on && (intent?.brightness_pct !== undefined || (row.state === "on" && typeof attrs.brightness === "number"))
    readonly property string powerService: {
        const id = on ? "light.turn_off" : "light.turn_on";
        if (actions.some(action => action.id === id)) return id;
        return actions.some(action => action.id === "light.toggle") ? "light.toggle" : "";
    }
    readonly property bool canControl: known && !!tile && tile.canAct
    readonly property bool canChooseColour: canControl && colour && colourField
    readonly property string targetKey: tile ? tile.actionContext : ""
    readonly property bool spacious: !!tile?.inCard && height >= 124 && width >= 260
    topPadding: spacious ? Math.round((height - 114) / 2) : 0
    spacing: spacious ? Theme.spaceL : Theme.spaceXs

    function send(field, value) {
        if (canControl && fields.some(spec => spec.name === field)) {
            const data = {};
            data[field] = value;
            tile.runLightAction("light.turn_on", data);
        }
    }

    RowLayout {
        width: parent.width
        visible: light.known || light.row.domain === "light"
        spacing: width < 200 ? Theme.spaceXs : Theme.spaceS
        Rectangle {
            objectName: "desktopLightBulb"
            visible: !light.tile?.inCard
            implicitWidth: light.width < 200 ? 32 : 40
            implicitHeight: implicitWidth
            radius: 12
            color: light.on ? Theme.wash(light.lampColour) : Theme.field
            Glyph {
                iconLibrary: light.tile?.iconLibrary ?? null
                anchors.centerIn: parent
                width: 24
                height: 24
                name: light.on ? "mdi:lightbulb-on" : "mdi:lightbulb-outline"
                ink: light.on ? light.lampColour : Theme.muted
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            implicitHeight: titleMetrics.height + captionMetrics.height
            FontMetrics { id: titleMetrics; font: stateLabel.font }
            FontMetrics { id: captionMetrics; font: brightnessLabel.font }
            PanelLabel {
                id: stateLabel
                objectName: "desktopLightState"
                anchors.left: parent.left
                width: Math.min(parent.width, Math.ceil(Math.max(titleMetrics.advanceWidth(qsTr("On")), titleMetrics.advanceWidth(qsTr("Off")))) + 2)
                height: titleMetrics.height
                visible: light.known
                text: light.on ? qsTr("On") : qsTr("Off")
                color: light.on && light.lampLuma > 0.52 ? light.lampColour : Theme.ink
                font.features: ({"tnum": 1})
                font.pixelSize: light.spacious ? Theme.fontDisplay : Theme.fontReading
                font.weight: Font.DemiBold
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
            }
            PanelLabel {
                objectName: "desktopLightUpdating"
                anchors.left: stateLabel.right
                anchors.leftMargin: Math.min(Theme.spaceXs, parent.width - stateLabel.width)
                anchors.right: parent.right
                anchors.baseline: stateLabel.baseline
                visible: !!light.intent && light.known
                text: qsTr("Updating…")
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
            }
            PanelLabel {
                id: brightnessLabel
                objectName: "desktopLightBrightnessLabel"
                anchors.top: stateLabel.bottom
                width: parent.width
                height: captionMetrics.height
                visible: light.supportsBrightness && light.known
                text: light.levelKnown || brightness.pressed || (light.known && !light.on)
                      ? qsTr("%1% brightness").arg(brightness.pressed ? Math.round(brightness.value) : light.percent) : qsTr("Brightness —")
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
            }
        }
        QuietButton {
            objectName: "desktopLightDetails"
            visible: light.hasOptions || light.layoutFeatures.effects || (light.attrs.supported_features === undefined && !!light.offLayout?.effects)
            enabled: light.hasOptions
            compact: true
            glyph: "settings"
            Accessible.name: qsTr("Light settings")
            ToolTip.text: Accessible.name
            onClicked: details.createObject(light).open()
        }
        RoundButton {
            id: power
            objectName: "desktopLightPower"
            enabled: light.canControl && !!light.powerService && !(light.intent && light.powerService === "light.toggle")
            opacity: enabled || light.intent ? 1 : 0.55
            Layout.preferredWidth: light.spacious ? 50 : 38
            Layout.preferredHeight: light.spacious ? 50 : 38
            Accessible.name: light.on ? qsTr("Turn light off") : qsTr("Turn light on")
            ToolTip.visible: hovered || visualFocus
            ToolTip.delay: Theme.toolTipDelay
            ToolTip.text: Accessible.name
            contentItem: Glyph {
                iconLibrary: light.tile?.iconLibrary ?? null
                name: "mdi:power"
                ink: light.on && !power.down && light.lampLuma > 0.52 ? Theme.accentText : Theme.ink
            }
            padding: light.spacious ? 12 : 9
            background: Rectangle {
                radius: width / 2
                color: power.down ? Theme.pressed : light.on ? light.lampColour : power.hovered ? Theme.hover : Theme.button
                border.color: power.visualFocus ? Theme.accent : "transparent"
                border.width: 2
            }
            onClicked: if (enabled) light.tile.runLightAction(light.powerService, {})
        }
    }
    RowLayout {
        width: parent.width
        visible: light.supportsBrightness || light.colour
        spacing: Theme.spaceS
        LightLevelSlider {
            id: brightness
            objectName: "desktopLightBrightness"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            visible: light.supportsBrightness
            enabled: light.canControl && !!light.dimmer
            from: light.dimmer?.min ?? 0
            to: light.dimmer?.max ?? 100
            stepSize: light.dimmer?.step ?? 1
            reading: light.percent
            positionKnown: light.known && (!light.on || light.levelKnown)
            compact: !light.spacious
            tint: light.known && light.on && light.lampLuma > 0.42 ? light.lampColour : Theme.accent
            targetKey: light.targetKey
            Accessible.name: qsTr("Light brightness")
            ToolTip.text: Accessible.name
            onCommitted: level => { if (enabled) light.send("brightness_pct", Math.round(level)); }
        }
        Button {
            id: colourButton
            objectName: "desktopLightColour"
            visible: light.colour
            enabled: light.canChooseColour
            implicitHeight: Theme.compactHeight
            horizontalPadding: Theme.spaceS
            text: qsTr("Colour")
            Accessible.name: qsTr("Choose light colour")
            contentItem: RowLayout {
                spacing: Theme.spaceXs
                Rectangle {
                    implicitWidth: 14
                    implicitHeight: 14
                    radius: width / 2
                    color: light.rgb ? light.lampColour : Theme.accent
                    border.color: Theme.secondary
                }
                PanelLabel { text: colourButton.text; color: colourButton.enabled ? Theme.ink : Theme.muted }
            }
            background: Rectangle {
                radius: Theme.cornerRadius
                color: colourButton.down ? Theme.pressed : colourButton.hovered ? Theme.hover : Theme.button
                border.color: colourButton.visualFocus ? Theme.accent : Theme.outline
            }
            onClicked: {
                if (!enabled || picker.status !== Loader.Ready) return;
                picker.item.targetKey = light.targetKey;
                picker.item.color = light.lampColour;
                picker.item.open();
            }
        }
    }
    Loader {
        id: picker
        active: light.colour
        visible: false
        sourceComponent: Platform.ColorDialog {
            id: dialog
            objectName: "desktopLightColourPicker"
            property string targetKey: ""
            title: qsTr("Light colour")
            onAccepted: {
                if (light.canChooseColour && targetKey === light.targetKey)
                    light.send("rgb_color", [Math.round(color.r * 255), Math.round(color.g * 255), Math.round(color.b * 255)]);
            }
            Connections {
                target: light
                function onCanChooseColourChanged() { if (!light.canChooseColour && dialog.visible) dialog.close(); }
                function onTargetKeyChanged() { if (dialog.visible) dialog.close(); }
            }
        }
    }
    Component {
        id: details
        LightOptions { lightTile: light; onClosed: destroy() }
    }
}
