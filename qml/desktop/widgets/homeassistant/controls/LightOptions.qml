import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ".."
import "../../../controls"

GridPopup {
    id: details
    required property var lightTile
    readonly property var kelvinValue: lightTile.intent?.color_temp_kelvin ?? lightTile.attrs.color_temp_kelvin
    readonly property bool kelvinKnown: lightTile.on && typeof kelvinValue === "number"
    readonly property real kelvinMinimum: lightTile.temperature?.min ?? lightTile.attrs.min_color_temp_kelvin ?? 2000
    readonly property real kelvinMaximum: lightTile.temperature?.max ?? lightTile.attrs.max_color_temp_kelvin ?? 6535

    objectName: "desktopLightOptions"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(332, parent ? parent.width - 16 : 332)
    height: Math.min(form.implicitHeight + 2 * padding, parent ? parent.height - 16 : 420)
    padding: Theme.spaceL
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Connections {
        target: details.lightTile
        function onTargetKeyChanged() { details.close() }
        function onHasOptionsChanged() { if (!details.lightTile.hasOptions) details.close() }
    }
    background: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.surface
        border.color: Theme.outline
    }
    contentItem: ScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            id: form
            width: scroll.availableWidth
            spacing: Theme.spaceM

            RowLayout {
                Layout.fillWidth: true
                PanelLabel {
                    Layout.fillWidth: true
                    text: details.lightTile.row.name || qsTr("Light settings")
                    color: Theme.ink
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
                QuietButton {
                    compact: true
                    glyph: "close"
                    Accessible.name: qsTr("Close light settings")
                    onClicked: details.close()
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: details.lightTile.supportsTemperature
                spacing: Theme.spaceXs
                RowLayout {
                    Layout.fillWidth: true
                    PanelLabel { Layout.fillWidth: true; text: qsTr("Colour temperature") }
                    PanelLabel {
                        visible: kelvin.pressed || details.kelvinKnown
                        text: qsTr("%1 K").arg(Math.round(kelvin.pressed ? kelvin.value : kelvin.reading))
                        color: Theme.ink
                    }
                }
                LightLevelSlider {
                    id: kelvin
                    objectName: "desktopLightTemperature"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    visible: details.kelvinMaximum > details.kelvinMinimum && details.kelvinMinimum > 0
                    enabled: details.lightTile.canControl && !!details.lightTile.temperature
                    from: details.kelvinMinimum
                    to: details.kelvinMaximum
                    stepSize: details.lightTile.temperature?.step ?? 1
                    reading: details.kelvinKnown ? details.kelvinValue : from
                    targetKey: details.lightTile.targetKey
                    Accessible.name: qsTr("Light colour temperature in kelvin")
                    onCommitted: value => { if (enabled) details.lightTile.send("color_temp_kelvin", Math.round(value)); }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: details.lightTile.effects.length > 0
                spacing: Theme.spaceXs
                PanelLabel { text: qsTr("Effect") }
                ChoiceBox {
                    objectName: "desktopLightEffect"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    enabled: details.lightTile.canControl && !!details.lightTile.effect
                    model: details.lightTile.effects
                    currentIndex: details.lightTile.effects.indexOf(details.lightTile.intent?.effect ?? details.lightTile.attrs.effect)
                    displayText: currentIndex >= 0 ? currentText : qsTr("Choose an effect")
                    Accessible.name: qsTr("Light effect")
                    onActivated: index => {
                        if (enabled && index >= 0 && index < model.length)
                            details.lightTile.tile.runLightAction("light.set_effect", {effect: model[index]});
                    }
                }
            }
        }
    }
}
