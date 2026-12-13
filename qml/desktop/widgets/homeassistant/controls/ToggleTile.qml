import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import ".."
import "../../../controls"

RowLayout {
    id: root
    property var tile: null
    readonly property string targetState: tile ? String(tile.actionRow.state || "") : ""
    readonly property var action: tile?.descriptor || ({})
    readonly property bool directional: !!action.id && (action.id.endsWith(".turn_on") || action.id.endsWith(".turn_off"))
    ReadingLabel { Layout.fillWidth: true; text: root.tile?.hasReading ? (root.tile.valueText === "on" ? qsTr("On") : root.tile.valueText === "off" ? qsTr("Off") : root.tile.valueText) : "—" }
    ActionButton {
        objectName: "desktopDirectionalSwitch"
        compact: true
        visible: root.directional
        enabled: visible && !!root.tile?.canAct
        text: root.action.label || root.action.id || ""
        onClicked: if (enabled) root.tile.run(root.action, {})
    }
    AbstractButton {
        id: power
        objectName: "desktopToggleSwitch"
        visible: !root.directional
        readonly property bool reportedOn: root.targetState === "on"
        Accessible.role: Accessible.CheckBox
        Accessible.checked: reportedOn
        enabled: visible && !!root.tile?.canAct && !!root.action.id && root.action.id.endsWith(".toggle")
        Accessible.name: root.action.label || qsTr("Toggle")
        implicitWidth: 54
        implicitHeight: 36
        indicator: Rectangle {
            anchors.centerIn: parent
            width: 48; height: 26
            radius: height / 2
            color: power.reportedOn && power.enabled ? Theme.accent : Theme.button
            border.color: power.visualFocus ? Theme.ink : power.reportedOn && power.enabled ? Theme.accent : Theme.outlineStrong
            Rectangle {
                x: power.reportedOn ? 25 : 3
                y: 3
                width: 20; height: 20
                radius: 10
                color: power.reportedOn && power.enabled ? Theme.accentText : Theme.secondary
            }
        }
        onClicked: if (enabled) root.tile.run(root.action, {})
    }
}
