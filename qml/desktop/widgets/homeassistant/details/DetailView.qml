import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"
import "../Bindings.js" as Bindings

ColumnLayout {
    id: view
    property var tile: null
    property string kind: ""
    property int intervalMs: 60000
    property var detailData: ({})
    property string pending: ""
    property string message: ""
    property bool showStatus: true
    readonly property string identity: tile ? Bindings.key(tile.sourceBinding) : ""
    readonly property bool ready: !!tile && tile.activeOnBoard && !!tile.sourceBinding.entityId
        && (tile.hasReading || (kind === "image" && tile.displayRow.available === true && !tile.statusText))
    function reload() {
        if (!ready || !kind || pending) return;
        message = "";
        pending = tile.bridge.detail(tile.sourceBinding.installationId, Bindings.wire(tile.sourceBinding), kind,
                                    kind === "history" ? {hours: 1} : {});
    }
    function reset() {
        if (pending && tile && tile.bridge) tile.bridge.cancel(pending);
        pending = ""; detailData = {}; message = "";
        if (ready) Qt.callLater(reload);
    }
    Component.onDestruction: if (pending && tile && tile.bridge) tile.bridge.cancel(pending)
    onIdentityChanged: reset()
    onReadyChanged: reset()
    Connections {
        target: view.tile ? view.tile.bridge : null
        function onResult(requestId, ok, payload) {
            if (!view.pending || requestId !== view.pending) return;
            view.pending = "";
            view.detailData = ok ? payload.data || {} : {};
            view.message = ok ? "" : payload.message || qsTr("Details unavailable.");
        }
    }
    Timer {
        interval: view.intervalMs
        running: view.ready
        repeat: true
        onTriggered: view.reload()
    }
    PanelLabel {
        Layout.fillWidth: true
        visible: view.showStatus && !!text
        text: view.message || (view.pending && !Object.keys(view.detailData).length ? qsTr("Loading…") : "")
        color: Theme.muted
    }
}
