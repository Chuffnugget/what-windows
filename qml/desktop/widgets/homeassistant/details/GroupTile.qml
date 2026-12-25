import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ".."
import "../Bindings.js" as Bindings
import "../../../controls"

DetailView {
    id: group
    kind: "group"
    PanelLabel {
        Layout.fillWidth: true
        visible: !!group.tile?.hasReading
        text: group.tile?.valueText || ""
        color: Theme.ink
        font.weight: Font.DemiBold
    }
    ListView {
        id: members
        objectName: "desktopGroupMembers"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: group.detailData.items || []
        ScrollBar.vertical: ScrollBar { id: bar }
        delegate: RowLayout {
            id: row
            required property var modelData
            width: Math.max(0, members.width - (bar.visible ? bar.width : 0))
            height: Math.max(30, implicitHeight)
            spacing: Theme.spaceM
            PanelLabel {
                Layout.fillWidth: true
                text: row.modelData.name || row.modelData.entity_id
                maximumLineCount: 1
                elide: Text.ElideRight
            }
            PanelLabel {
                Layout.maximumWidth: row.width / 2
                text: [Bindings.readable(row.modelData.state ?? "", undefined, row.modelData), row.modelData.unit]
                    .filter(part => part !== undefined && part !== null && part !== "").join(" ")
                color: Theme.ink
                maximumLineCount: 1
                elide: Text.ElideRight
            }
        }
        PanelLabel {
            visible: group.ready && !group.pending && !group.message && group.detailData.items !== undefined && !members.count
            width: members.width
            text: qsTr("No shared members are available")
        }
    }
}
