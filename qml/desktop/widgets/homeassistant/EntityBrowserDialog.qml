import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../controls"

GridPopup {
    id: dialog
    objectName: "desktopEntityBrowserDialog"
    property var bridge: null
    property string heading: ""
    property string kind: "all"
    property bool actionTargets: false
    property string initialInstallation: ""
    signal chosen(var installation, var row)
    signal browseReadingsRequested()
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(760, parent ? parent.width - 24 : 760)
    height: Math.min(596, parent ? parent.height - 24 : 596)
    padding: Theme.spaceL
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onOpened: if (browser.item) browser.item.focusSearch()
    background: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.surface
        border.color: Theme.accent
    }
    contentItem: ColumnLayout {
        spacing: Theme.spaceM
        RowLayout {
            Layout.fillWidth: true
            PanelLabel {
                Layout.fillWidth: true
                color: Theme.ink
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
                text: dialog.heading
            }
            QuietButton {
                compact: true
                glyph: "close"
                Accessible.name: qsTr("Close entity browser")
                onClicked: dialog.close()
            }
        }
        Loader {
            id: browser
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: dialog.visible
            sourceComponent: EntityPicker {
                bridge: dialog.bridge
                kind: dialog.kind
                actionTargets: dialog.actionTargets
                initialInstallation: dialog.initialInstallation
                onBrowseReadingsRequested: dialog.browseReadingsRequested()
                onChosen: (installation, row) => dialog.chosen(installation, row)
            }
        }
    }
}
