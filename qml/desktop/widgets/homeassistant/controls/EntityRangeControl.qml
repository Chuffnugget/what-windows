import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation

ColumnLayout {
    id: range
    required property var tile
    required property var action
    required property bool mayWrite
    readonly property var row: tile?.displayRow || ({})
    readonly property var low: tile?.previewValue(action, "target_temp_low", row.attributes?.target_temp_low)
    readonly property var high: tile?.previewValue(action, "target_temp_high", row.attributes?.target_temp_high)
    readonly property var fields: action.fields || []
    readonly property real minimum: Math.max(fields[0]?.min ?? 0, fields[1]?.min ?? 0)
    readonly property real maximum: Math.min(fields[0]?.max ?? 0, fields[1]?.max ?? 0)
    readonly property bool known: Presentation.validNumber(low) && Presentation.validNumber(high)
        && minimum < maximum && low >= minimum && high <= maximum && low <= high
    spacing: 0
    RowLayout {
        Layout.fillWidth: true
        PanelLabel { Layout.fillWidth: true; text: range.action.label || "" }
        PanelLabel {
            visible: range.known
            color: Theme.ink
            text: Presentation.displayNumber(range.row, "target_temp_low", bounds.first.pressed ? bounds.first.value : range.low)
                + " – " + Presentation.displayNumber(range.row, "target_temp_high", bounds.second.pressed ? bounds.second.value : range.high)
        }
    }
    RangeSlider {
        id: bounds
        objectName: "desktopRange-" + range.action.id
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        visible: range.known
        enabled: range.mayWrite && range.known
        implicitHeight: Theme.compactHeight
        from: range.minimum
        to: Math.max(range.minimum, range.maximum)
        stepSize: range.fields[0]?.step ?? 0
        snapMode: RangeSlider.SnapAlways
        Accessible.name: range.action.label || ""
        horizontalPadding: Theme.spaceS
        readonly property bool dragging: first.pressed || second.pressed
        property string editTarget: ""
        property bool changed: false
        property real editedLow: 0
        property real editedHigh: 0
        function sync() {
            if (!dragging && range.known) setValues(range.low, range.high)
        }
        function send() {
            if (enabled && editTarget === range.tile.actionContext)
                range.tile.runEntityAction(range.action, {target_temp_low: editedLow, target_temp_high: editedHigh})
        }
        function moved() {
            if (!enabled) return
            editedLow = first.value
            editedHigh = second.value
            if (dragging) changed = true
            else { editTarget = range.tile.actionContext; send(); sync() }
        }
        first.onMoved: moved()
        second.onMoved: moved()
        onDraggingChanged: {
            if (dragging) {
                changed = false
                editTarget = range.tile?.actionContext || ""
            } else {
                if (changed) send()
                changed = false
                sync()
            }
        }
        Component.onCompleted: sync()
        Connections {
            target: range
            function onLowChanged() { bounds.sync() }
            function onHighChanged() { bounds.sync() }
            function onKnownChanged() { bounds.sync() }
        }
        background: Rectangle {
            x: bounds.leftPadding
            y: (bounds.height - height) / 2
            width: bounds.availableWidth
            height: 6
            radius: 3
            color: Theme.outline
            Rectangle {
                x: Math.min(bounds.first.visualPosition, bounds.second.visualPosition) * parent.width
                width: Math.abs(bounds.second.visualPosition - bounds.first.visualPosition) * parent.width
                height: parent.height
                radius: parent.radius
                color: bounds.enabled ? Theme.accent : Theme.muted
            }
        }
        component Thumb: Rectangle {
            required property real position
            x: bounds.leftPadding + position * (bounds.availableWidth - width)
            y: (bounds.height - height) / 2
            width: 14
            height: 20
            radius: 6
            color: bounds.enabled ? Theme.ink : Theme.muted
            border.color: Theme.accent
            border.width: bounds.visualFocus ? 2 : 0
        }
        first.handle: Thumb { position: bounds.first.visualPosition }
        second.handle: Thumb { position: bounds.second.visualPosition }
    }
    QuietButton {
        visible: !range.known
        enabled: range.mayWrite
        compact: true
        text: qsTr("Set range…")
        onClicked: if (enabled) range.tile.runEntityAction(range.action, {}, true)
    }
}
