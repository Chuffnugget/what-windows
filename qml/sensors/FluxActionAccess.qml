import QtQuick
import "../controls"

Row {
    id: accessRow

    required property var row
    readonly property bool monitor: row.control === "ddc"
    spacing: 4

    PermissionBadge {
        objectName: accessRow.monitor ? "ddcLocalAccess" : "fluxLocalAccess"
        width: 40
        compact: true
        text: accessRow.row.haAllowed ? qsTr("On") : qsTr("Off")
        access: accessRow.row.haAllowed ? PermissionBadge.Controls : PermissionBadge.Blocked
        Accessible.name: qsTr("%1, local Home Assistant control, %2").arg(accessRow.row.name).arg(text)
        help: accessRow.row.haAllowed
            ? qsTr("WHAT allows this action over local Home Assistant connections. Each installation also needs control permission.")
            : accessRow.monitor ? qsTr("To allow this action, enable Home Assistant monitor control in Modules → Windows → Displays.")
            : qsTr("To allow this action, enable Allow Home Assistant Control in Modules → f.lux → Extended Controls.")
    }

    PermissionBadge {
        objectName: accessRow.monitor ? "ddcCloudAccess" : "fluxCloudAccess"
        width: 40
        compact: true
        text: accessRow.row.cloudAllowed ? qsTr("On") : qsTr("Off")
        access: accessRow.row.cloudAllowed ? PermissionBadge.Cloud : PermissionBadge.Blocked
        Accessible.name: qsTr("%1, cloud Home Assistant control, %2").arg(accessRow.row.name).arg(text)
        help: accessRow.row.cloudAllowed
            ? qsTr("WHAT allows this action over cloud Home Assistant connections. Each installation also needs control permission.")
            : accessRow.monitor ? qsTr("Cloud control requires both Home Assistant and cloud monitor permissions in Modules → Windows → Displays.")
            : qsTr("Cloud control requires both Allow Home Assistant Control and Allow Control over Cloud Connections in Modules → f.lux → Extended Controls.")
    }
}
