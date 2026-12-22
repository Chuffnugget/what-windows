// qml/widgets/SettingsWidget.qml
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

Item {
    id: root
    property bool showHeading: true
    anchors.fill: parent

    property string friendlyName: "Settings"
    property var board: null

    function save(key, value) {
        if (!backendManager || (board && board.exiting))
            return;
        console.log("[SettingsWidget] save", key, "=", value);
        backendManager.saveSetting(key, value);
    }

    WidgetScroll {
        id: widgetScroll
        anchors.fill: parent
        ColumnLayout {
            width: widgetScroll.availableWidth - 12
            spacing: Theme.spaceM

            Text {
                font.family: Theme.fontFamily
                visible: root.showHeading
                text: qsTr("WHAT Desktop settings")
                color: Theme.ink
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
            }

            Rectangle {
                visible: root.showHeading
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.separator
            }

            AccentColorEditor {
                Layout.fillWidth: true
                board: root.board
            }

            OptionCheckBox {
                objectName: "menuAnimationsToggle"
                Layout.fillWidth: true
                text: qsTr("Animate menus")
                checked: Theme.menuAnimations
                onToggled: root.save("ui.menuAnimations", checked)
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.separator
            }

            Text {
                font.family: Theme.fontFamily
                text: qsTr("Adjust the grid and zoom in Board & navigation.")
                color: Theme.muted
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            BackgroundColorEditor {
                Layout.fillWidth: true
                board: root.board
                settings: backendManager
            }

            BackgroundColorEditor {
                objectName: "sidebarColorEditor"
                Layout.fillWidth: true
                board: root.board
                settings: backendManager
                settingPrefix: "ui.sidebarBg"
                defaultColor: Theme.sidebar
                label: qsTr("Sidebar background")
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }
}
