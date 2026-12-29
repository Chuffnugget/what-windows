pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation
import "../Bindings.js" as Bindings

WidgetScroll {
    id: pane
    reserveResizeHandle: !!tile?.inCard
    property var tile: null
    readonly property var row: tile ? tile.displayRow : ({})
    readonly property var presentation: tile?.widgetSettings?.presentation
    readonly property var actions: Presentation.cardControls(row, presentation,
        Presentation.controls(row, tile?.entityCapabilities, row.actions))
    readonly property var byKey: {
        const map = new Map()
        for (const descriptor of actions) map.set(Presentation.key(descriptor), descriptor)
        return map
    }
    // Keep the same delegates when only a reading changes, including during a drag or edit.
    readonly property var buttons: actions.filter(action => Presentation.typeFor(action, row) === "button")
    readonly property bool blind: !!tile?.inCard && row.domain === "cover" && presentation?._whatBlind === true
    readonly property var blindCommands: blind
        ? ["cover.open_cover", "cover.stop_cover", "cover.close_cover"].map(
            id => buttons.find(action => action.id === id && !action.fields?.length)).filter(Boolean) : []
    readonly property string primaryKeys: JSON.stringify(buttons.filter(action => !blindCommands.includes(action)
        && Presentation.primaryButton(row, action)).map(Presentation.key))
    readonly property string secondaryKeys: JSON.stringify(buttons.filter(action => !Presentation.primaryButton(row, action)).map(Presentation.key))
    readonly property string fieldKeys: JSON.stringify(actions.filter(action => Presentation.typeFor(action, row) !== "button").map(Presentation.key))
    contentHeight: form.implicitHeight

    ColumnLayout {
        id: form
        width: Math.max(0, pane.availableWidth - (pane.contentHeight > pane.availableHeight ? 10 : 0))
        spacing: Theme.spaceS
        DeviceFace {
            Layout.fillWidth: true
            tile: pane.blind ? null : pane.tile
            stateObjectName: "desktopAutoStateLabel"
        }
        Loader {
            active: pane.blind
            visible: active
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            sourceComponent: RowLayout {
                layoutDirection: pane.presentation?.buttons_position === "right" ? Qt.RightToLeft : Qt.LeftToRight
                spacing: Theme.spaceM
                CommandButtons {
                    stacked: true
                    keys: JSON.stringify(pane.blindCommands.map(Presentation.key))
                    Layout.preferredWidth: 44
                    Layout.maximumWidth: 44
                }
                Rectangle {
                    id: shade
                    objectName: "desktopBlind"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    // Keep the position field or tilt controls in view when supplied.
                    implicitHeight: pane.fieldKeys === "[]" && pane.primaryKeys === "[]" && pane.secondaryKeys === "[]"
                        ? Math.max(108, Math.min(240, pane.availableHeight))
                        : 3 * Theme.compactHeight + 2 * Theme.spaceXs
                    readonly property color slatColor: pane.tile?.widgetSettings?.iconColor || Theme.ink
                    readonly property var position: pane.row.attributes?.current_position
                    readonly property real openPercent: !pane.tile?.hasReading ? -1
                        : Presentation.validNumber(position) && Number(position) >= 0 && Number(position) <= 100
                            ? Number(position) : pane.row.state === "closed" ? 0 : -1
                    color: Theme.canvas
                    radius: Theme.cornerRadius
                    border.color: Theme.outlineStrong
                    clip: true
                    Item {
                        id: rails
                        anchors.fill: parent
                        anchors.margins: 5
                        visible: shade.openPercent >= 0
                        Rectangle {
                            width: parent.width
                            height: parent.height * (1 - Math.max(0, shade.openPercent) / 100)
                            color: shade.slatColor
                            clip: true
                            Repeater {
                                model: Math.max(1, Math.round(rails.height / 10))
                                Rectangle {
                                    required property int index
                                    y: (index + 1) * 10 - 2
                                    width: parent.width
                                    height: 2
                                    color: Qt.rgba(0, 0, 0, .21)
                                }
                            }
                        }
                        Rectangle {
                            width: parent.width
                            height: 4
                            radius: 2
                            color: shade.slatColor
                        }
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        color: Theme.surface
                        radius: Theme.cornerRadius
                        width: Math.min(parent.width, caption.implicitWidth + Theme.spaceL)
                        height: caption.implicitHeight + Theme.spaceS
                        PanelLabel {
                            id: caption
                            objectName: "desktopAutoStateLabel"
                            anchors.centerIn: parent
                            width: Math.max(0, parent.width - Theme.spaceM)
                            horizontalAlignment: Text.AlignHCenter
                            color: Theme.ink
                            maximumLineCount: 1
                            elide: Text.ElideRight
                            font.weight: Font.DemiBold
                            font.pixelSize: Theme.fontBody
                            text: {
                                if (!pane.tile?.hasReading) return qsTr("Unavailable")
                                const state = Presentation.humanState(pane.row.state)
                                if (shade.openPercent < 0) return state
                                const percent = Bindings.readable(shade.openPercent)
                                return ["opening", "closing"].includes(pane.row.state)
                                    ? qsTr("%1 · %2%").arg(state).arg(percent) : qsTr("%1% open").arg(percent)
                            }
                        }
                    }
                }
            }
        }
        CommandButtons { keys: pane.primaryKeys }
        Repeater {
            model: JSON.parse(pane.fieldKeys)
            delegate: EntityActionControl {
                required property string modelData
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                tile: pane.tile
                action: pane.byKey.get(modelData) || ({})
            }
        }
        CommandButtons { keys: pane.secondaryKeys }
    }
    component CommandButtons: Flow {
        id: group
        required property string keys
        property bool stacked: false
        Layout.fillWidth: !stacked
        Layout.preferredHeight: implicitHeight
        visible: commands.count > 0
        spacing: Theme.spaceXs
        Repeater {
            id: commands
            model: JSON.parse(group.keys)
            delegate: ActionButton {
                required property string modelData
                readonly property var descriptor: pane.byKey.get(modelData)
                objectName: "desktopAction-" + (descriptor?.id || "")
                compact: true
                readonly property bool transport: !!descriptor && ["media_player.media_play", "media_player.media_pause",
                    "media_player.media_previous_track", "media_player.media_next_track", "media_player.media_stop"].includes(descriptor.id) && !!glyph
                primary: transport && descriptor.id === (pane.row.state === "playing" ? "media_player.media_pause" : "media_player.media_play")
                width: group.stacked ? group.width : Math.min(transport ? 54 : implicitWidth, group.width)
                Accessible.name: [descriptor?.label, pane.tile?.actionTargetName || pane.row.name].filter(Boolean).join(" · ")
                ToolTip.text: Accessible.name
                enabled: !!pane.tile && pane.tile.canAct && !!descriptor && !!pane.tile.grantedEntityAction(descriptor)
                text: transport || group.stacked ? "" : descriptor?.label || ""
                glyph: Presentation.actionIcon(descriptor?.id)
                onClicked: if (enabled) pane.tile.runEntityAction(descriptor, {}, !!descriptor.fields?.length)
            }
        }
    }
}
