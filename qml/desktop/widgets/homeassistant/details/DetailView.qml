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
    property bool paceRefresh: false
    property double requestedAt: 0
    property bool autoRefresh: true
    property var detailOptions: kind === "history" ? {hours: 1} : ({})
    property var detailData: ({})
    property string pending: ""
    property string message: ""
    property bool showStatus: true
    readonly property string identity: tile ? JSON.stringify([Bindings.key(tile.sourceBinding),
        tile.displayRow?.registry_id || ""]) : ""
    readonly property bool ready: !!tile && tile.activeOnBoard && !!tile.sourceBinding.entityId
        && (kind === "history" ? tile.historyAccessible : tile.hasReading ||
            (kind === "image" && tile.displayRow.available === true && !tile.statusText))
    function reload() {
        if (!ready || !kind || pending) return;
        const options = detailOptions;
        if (!Object.keys(detailData).length) message = "";
        if (paceRefresh) requestedAt = Date.now();
        pending = tile.bridge.detail(tile.sourceBinding.installationId, Bindings.wire(tile.sourceBinding), kind, options);
    }
    function reset() {
        if (pending && tile && tile.bridge) tile.bridge.cancel(pending);
        pending = ""; detailData = {}; message = ""; requestedAt = 0;
        if (ready) Qt.callLater(reload);
    }
    Component.onDestruction: if (pending && tile && tile.bridge) tile.bridge.cancel(pending)
    onIdentityChanged: reset()
    onReadyChanged: reset()
    Connections {
        target: view.tile ? view.tile.bridge : null
        function onResult(requestId, ok, payload) {
            if (!view.pending || requestId !== view.pending) return;
            if (ok) view.detailData = payload.data || {};
            else if (payload.code !== "busy" && payload.code !== "timeout"
                     && !(view.kind === "camera" && payload.code === "snapshot_unavailable")) view.detailData = {};
            view.message = ok ? "" : payload.message || qsTr("Details unavailable.");
            view.pending = "";
        }
    }
    Timer {
        // Count capture and decode time towards a frame period. A slow response
        // can trigger one new request, never a burst of catch-up requests.
        interval: view.paceRefresh && view.autoRefresh && view.requestedAt
            ? Math.max(1, view.intervalMs - Math.max(0, Date.now() - view.requestedAt)) : view.intervalMs
        running: view.ready && view.autoRefresh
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
