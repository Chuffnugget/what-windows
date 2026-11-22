import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import ".."
import "../../../controls"

RowLayout {
    id: root
    property var tile: null
    readonly property string targetState: tile ? String(tile.actionRow.state || "") : ""
    readonly property var action: {
        if (!tile) return {};
        const commands = tile.actionRow.actions || [];
        return commands.find(item => item.id.endsWith(".toggle"))
            || commands.find(item => item.id.endsWith(targetState === "on" ? ".turn_off" : ".turn_on")) || ({});
    }
    ReadingLabel { Layout.fillWidth: true; text: root.tile?.hasReading ? (root.tile.valueText === "on" ? qsTr("On") : root.tile.valueText === "off" ? qsTr("Off") : root.tile.valueText) : "—" }
    AbstractButton {
        id: power
        readonly property bool reportedOn: root.targetState === "on"
        Accessible.role: Accessible.CheckBox
        Accessible.checked: reportedOn
        enabled: !!root.tile && root.tile.canAct && !!root.action.id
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
