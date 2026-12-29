import QtQuick
import QtQuick.Controls.Basic
import "../controls"

Column {
    id: root
    property var board: null
    property var profiles: backendManager.profileNames
    property string current: backendManager.loadSetting("profile.current", "default")
    spacing: height < 102 ? Theme.spaceXs : Theme.spaceS
    Text {
        width: parent.width
        visible: root.height >= 102
        text: qsTr("Active profile")
        textFormat: Text.PlainText
        color: Theme.secondary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontCaption
    }
    ChoiceBox {
        width: parent.width
        model: root.profiles
        currentIndex: root.profiles.indexOf(root.current)
        Accessible.name: qsTr("Desktop profile · %1").arg(root.current)
        onActivated: index => {
            if (!root.board || !root.board.selectProfile(root.profiles[index]))
                currentIndex = Qt.binding(() => root.profiles.indexOf(root.current));
        }
    }
    QuietButton {
        compact: true
        text: qsTr("Manage profiles")
        onClicked: if (root.board) root.board.openInspector("profiles")
    }
    Connections {
        target: backendManager
        function onSettingsChanged(key, value) {
            if (key === "profile.current") root.current = String(value);
        }
    }
}
