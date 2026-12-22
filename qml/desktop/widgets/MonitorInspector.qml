pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: editor
    property var board
    property var widget
    property bool inCard: false
    readonly property string monitorId: typeof widget?.settings?.monitorId === "string" ? widget.settings.monitorId : ""
    readonly property var displays: backendManager.displays
    // Bind to the saved identity. Never redirect a detached screen to another output.
    readonly property string choices: JSON.stringify((displays.monitors ?? []).filter(row => row.enabled)
        .map(row => ({id: row.id, name: row.name})))
    readonly property var monitors: JSON.parse(choices)
    spacing: Theme.spaceS
    Label {
        visible: !editor.inCard
        text: qsTr("Monitor on this PC")
        color: Theme.secondary
        font.pixelSize: Theme.fontCaption
    }
    ChoiceBox {
        objectName: editor.inCard ? "monitorWidgetChoice" : "monitorInspectorChoice"
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        enabled: editor.monitors.length > 0 && !!editor.widget?.idKey && !!editor.board && !editor.board.exiting
        model: editor.monitors
        textRole: "name"
        valueRole: "id"
        currentIndex: editor.monitors.findIndex(row => row.id === editor.monitorId)
        onModelChanged: if (popup?.visible) popup.close()
        displayText: currentIndex >= 0 ? currentText : editor.monitorId ? qsTr("Saved monitor unavailable") : qsTr("Choose monitor")
        Accessible.name: qsTr("Monitor on this PC")
        onActivated: index => {
            const id = editor.monitors[index]?.id;
            if (enabled && id && editor.monitorId !== id)
                editor.board.patchWidgetSettings(editor.widget.idKey, {monitorId: id});
            currentIndex = Qt.binding(() => editor.monitors.findIndex(row => row.id === editor.monitorId));
        }
    }
    Label {
        visible: !editor.inCard
        Layout.fillWidth: true
        text: !editor.displays.enabled || !editor.displays.ddc_enabled
            ? qsTr("Enable Displays and DDC/CI in Modules → Windows → Displays.")
            : qsTr("The card remembers this monitor. Only controls reported by the monitor appear.")
        color: Theme.secondary
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontBody
    }
}
