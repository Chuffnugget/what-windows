import QtQuick
import "../controls"

Row {
    id: accessRow

    required property var row
    readonly property string family: row.source === "icue" ? "icue" : (row.control || "")
    readonly property bool localAllowed: (row.haAllowed ?? row.enabled) === true
    readonly property bool cloudAllowed: localAllowed && row.cloudAllowed === true
    readonly property string moduleHelp: {
        switch (family) {
        case "ddc": return qsTr("Enable Home Assistant monitor control in Modules → Windows → Displays.")
        case "display": return qsTr("Enable Home Assistant display control in Modules → Windows → Displays.")
        case "flux": return qsTr("Enable Home Assistant control in Modules → f.lux → Extended Controls.")
        case "icue": return row.icueAutomation
            ? qsTr("Enable Home Assistant control for profiles and device controls in Modules → iCUE.")
            : qsTr("Enable Home Assistant control for direct SDK access in Modules → iCUE.")
        case "beacn": return qsTr("Enable Home Assistant control in Modules → BEACN.")
        case "wallpaper": return qsTr("Enable Home Assistant control in Modules → Wallpaper Engine.")
        default: return qsTr("Enable Home Assistant control for this module.")
        }
    }
    spacing: 4

    PermissionBadge {
        objectName: accessRow.family + "LocalAccess"
        width: 40
        compact: true
        text: accessRow.localAllowed ? qsTr("On") : qsTr("Off")
        access: accessRow.localAllowed ? PermissionBadge.Controls : PermissionBadge.Blocked
        Accessible.name: qsTr("%1, local Home Assistant control, %2").arg(accessRow.row.name).arg(text)
        help: accessRow.localAllowed
            ? qsTr("WHAT allows this action over local Home Assistant connections. Each installation also needs control permission.")
            : accessRow.moduleHelp
    }

    PermissionBadge {
        objectName: accessRow.family + "CloudAccess"
        width: 40
        compact: true
        text: accessRow.cloudAllowed ? qsTr("On") : qsTr("Off")
        access: accessRow.cloudAllowed ? PermissionBadge.Cloud : PermissionBadge.Blocked
        Accessible.name: qsTr("%1, cloud Home Assistant control, %2").arg(accessRow.row.name).arg(text)
        help: accessRow.cloudAllowed
            ? qsTr("WHAT allows this action over cloud Home Assistant connections. Each installation also needs control permission.")
            : !accessRow.localAllowed ? accessRow.moduleHelp
            : accessRow.family === "ddc" ? qsTr("Enable cloud monitor control in Modules → Windows → Displays.")
            : accessRow.family === "flux" ? qsTr("Enable Allow Control over Cloud Connections in Modules → f.lux → Extended Controls.")
            : qsTr("Enable cloud access in this module’s settings.")
    }
}
