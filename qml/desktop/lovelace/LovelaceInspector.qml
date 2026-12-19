import QtQuick
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"

ColumnLayout {
    id: panel
    property var board: null
    property var widget: null
    spacing: Theme.spaceS
    PanelLabel {
        Layout.fillWidth: true
        text: panel.widget?.settings?.display?.installationName || qsTr("Choose an installation for this card.")
    }
    ActionButton {
        glyph: "dashboard"
        text: qsTr("Edit or copy Lovelace card")
        onClicked: panel.board?.openLovelace("card", panel.widget.idKey)
    }
}
