import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: editor
    property var board
    property var widget
    spacing: Theme.spaceS
    Label {
        Layout.fillWidth: true
        text: qsTr("The viewer reads the original file on this PC. Removing it from the board keeps the file. Shared profiles require a new file selection.")
        color: Theme.secondary
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontBody
    }
    ActionButton {
        text: editor.widget?.settings?.documentRef ? qsTr("Replace document") : qsTr("Choose document")
        onClicked: {
            const id = editor.widget?.idKey;
            const target = editor.board?.documentTarget(id);
            if (!target) return;
            const file = backendManager.chooseDocument();
            if (editor.widget?.idKey === id) editor.board?.attachDocument(id, file, target);
        }
    }
}
