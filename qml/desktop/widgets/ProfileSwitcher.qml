import QtQuick
import QtQuick.Controls.Basic
import "../controls"

Column {
    id: root
    property var board: null
    property var profiles: backendManager.profileNames
    property string current: backendManager.loadSetting("profile.current", "default")
    spacing: 12
    ChoiceBox {
        width: parent.width
        model: root.profiles
        currentIndex: root.profiles.indexOf(root.current)
        Accessible.name: qsTr("Desktop profile")
        onActivated: index => {
            if (root.board && root.board.flushAutoSave())
                backendManager.saveSetting("profile.current", root.profiles[index]);
        }
    }
    QuietButton {
        text: qsTr("Manage Profiles")
        onClicked: if (root.board) root.board.openInspector("profiles")
    }
    Connections {
        target: backendManager
        function onSettingsChanged(key, value) {
            if (key === "profile.current") root.current = String(value);
        }
    }
}
