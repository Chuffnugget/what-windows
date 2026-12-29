import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ".."
import "../../../controls"

DetailView {
    id: todo
    kind: "todo"
    readonly property var updateAction: (tile?.actionRow?.actions || []).find(action => action.id === "todo.update_item")
    readonly property string listState: tile?.displayRow?.state || ""
    property string updateRequest: ""

    function changeStatus(item) {
        if (!ready || !tile.canAct || !updateAction || !item.uid || pending) return;
        const live = (detailData.items || []).find(row => row.uid === item.uid);
        if (!live || live.status !== item.status) return;
        const status = live.status === "completed" ? "needs_action" : "completed";
        if (tile.runEntityAction(updateAction, {item: live.uid, status: status}, false))
            updateRequest = tile.pending;
    }

    onListStateChanged: if (ready) Qt.callLater(reloadRequested)
    Connections {
        target: todo.updateRequest ? todo.tile?.bridge || null : null
        function onResult(requestId, ok, payload) {
            if (!todo.updateRequest || requestId !== todo.updateRequest) return;
            todo.updateRequest = "";
            if (ok) todo.reset();
        }
    }

    ListView {
        id: list
        objectName: "desktopTodoItems"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: todo.detailData.items || []
        ScrollBar.vertical: ScrollBar {}
        delegate: OptionCheckBox {
            id: check
            required property var modelData
            width: ListView.view.width
            implicitHeight: Math.max(32, contentItem.implicitHeight + Theme.spaceS)
            text: modelData.summary
            enabled: todo.ready && !!todo.tile?.canAct && !!todo.updateAction && !!modelData.uid && !todo.pending
            checked: modelData.status === "completed"
            nextCheckState: () => check.checkState
            onClicked: todo.changeStatus(modelData)
            contentItem: PanelLabel {
                leftPadding: 20 + Theme.spaceS
                verticalAlignment: Text.AlignVCenter
                text: check.text
                color: check.checked ? Theme.muted : Theme.ink
                font.strikeout: check.checked
            }
        }
        PanelLabel {
            visible: todo.ready && !todo.pending && !todo.message && !list.count
            text: qsTr("No items")
        }
    }
    PanelLabel {
        visible: todo.detailData.has_more === true
        text: qsTr("Showing the first 50 items")
    }
}
