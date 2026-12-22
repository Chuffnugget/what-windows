import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation

WidgetScroll {
    id: pane
    reserveResizeHandle: !!tile?.inCard
    property var tile: null
    readonly property var row: tile ? tile.displayRow : ({})
    readonly property var actions: Presentation.controls(row, tile?.entityCapabilities, row.actions)
    readonly property var byKey: {
        const map = new Map()
        for (const descriptor of actions) map.set(Presentation.key(descriptor), descriptor)
        return map
    }
    // Keep the same delegates when only a reading changes, including during a drag or edit.
    readonly property var buttons: actions.filter(action => Presentation.typeFor(action, row) === "button")
    readonly property string primaryKeys: JSON.stringify(buttons.filter(action => Presentation.primaryButton(row, action)).map(Presentation.key))
    readonly property string secondaryKeys: JSON.stringify(buttons.filter(action => !Presentation.primaryButton(row, action)).map(Presentation.key))
    readonly property string fieldKeys: JSON.stringify(actions.filter(action => Presentation.typeFor(action, row) !== "button").map(Presentation.key))
    contentHeight: form.implicitHeight

    ColumnLayout {
        id: form
        width: Math.max(0, pane.availableWidth - (pane.contentHeight > pane.availableHeight ? 10 : 0))
        spacing: Theme.spaceS
        DeviceFace {
            Layout.fillWidth: true
            tile: pane.tile
            stateObjectName: "desktopAutoStateLabel"
        }
        ActionGroup { keys: pane.primaryKeys }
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
        ActionGroup { keys: pane.secondaryKeys }
    }
    component ActionGroup: Flow {
        id: group
        required property string keys
        Layout.fillWidth: true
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
                width: Math.min(transport ? 54 : implicitWidth, group.width)
                Accessible.name: [descriptor?.label, pane.tile?.actionTargetName || pane.row.name].filter(Boolean).join(" · ")
                ToolTip.text: Accessible.name
                enabled: !!pane.tile && pane.tile.canAct && !!descriptor && !!pane.tile.grantedEntityAction(descriptor)
                text: transport ? "" : descriptor?.label || ""
                glyph: Presentation.actionIcon(descriptor?.id)
                onClicked: if (enabled) pane.tile.runEntityAction(descriptor, {}, !!descriptor.fields?.length)
            }
        }
    }
}
