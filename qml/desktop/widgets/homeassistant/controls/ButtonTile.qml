import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"

ColumnLayout {
    id: root
    property var tile: null
    readonly property string kind: tile?.definition?.kind || ""
    readonly property bool timestamp: !!tile?.hasReading && ["scene","button","input_button"].includes(tile?.displayRow?.domain)
        && !tile?.sourceBinding?.attribute && Number.isFinite(Date.parse(tile.value))
    spacing: Theme.spaceXs
    PanelLabel {
        Layout.fillWidth: true
        visible: !!root.tile?.displayBinding.entityId && !!root.tile?.hasReading
        text: root.timestamp ? qsTr("Last used %1").arg(Qt.formatDateTime(new Date(root.tile.value), Qt.locale().dateTimeFormat(Locale.ShortFormat)))
            : root.tile?.displayRow?.domain === "script" && !root.tile?.sourceBinding?.attribute
                && ["on", "off"].includes(root.tile.value) ? (root.tile.value === "on" ? qsTr("Running") : qsTr("Idle"))
            : root.tile?.valueText || ""
        font.pixelSize: Theme.fontBody
    }
    ActionButton {
        Layout.alignment: Qt.AlignLeft
        Layout.maximumWidth: root.width
        compact: root.height < 70
        primary: root.kind === "HaButton"
        glyph: root.kind === "HaAdministration" ? "mdi:shield-lock" : root.kind === "HaAdvanced" ? "mdi:code-braces" : "mdi:play"
        text: root.tile ? root.tile.descriptor.label || qsTr("Choose an action") : ""
        enabled: !!root.tile && root.tile.canAct
        onClicked: root.tile.run(root.tile.descriptor, {})
    }
}
