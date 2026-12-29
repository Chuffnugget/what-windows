import QtQuick
import QtQuick.Layouts
import WHAT.Desktop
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
    property bool fetchDetails: true
    property var detailOptions: kind === "history" ? {hours: 1} : ({})
    readonly property var emptyData: ({})
    property var detailData: emptyData
    property string pending: ""
    readonly property DesktopHomeAssistant detailBridge: tile?.bridge ?? null
    property DesktopHomeAssistant pendingOwner: null
    property string message: ""
    property bool showStatus: true
    // A registry-bound camera follows HA renames. A name-only binding
    // must never silently switch to a different name.
    readonly property string detailEntityId: (kind === "camera" || kind === "image")
        && tile?.sourceBinding?.registryId && tile.displayRow?.registry_id === tile.sourceBinding.registryId
        && tile.displayRow?.domain === kind && tile.displayRow?.entity_id
        ? tile.displayRow.entity_id : tile?.sourceBinding?.entityId || ""
    readonly property string identity: tile ? JSON.stringify([Bindings.key(tile.sourceBinding),
        tile.displayRow?.registry_id || "", kind === "history" ? tile.displayRow?.entity_id || "" : detailEntityId]) : ""
    readonly property bool ready: !!tile && tile.activeOnBoard && !!tile.sourceBinding.entityId
        && (kind === "history" ? tile.historyAccessible : tile.hasReading ||
            (kind === "image" && tile.displayRow.available === true && !tile.statusText))
    // Queue a signal so that clearing the Loader context disconnects its
    // handler even before Qt deletes the item. A queued JS method can
    // otherwise run after the card has disappeared and access a dead context.
    signal reloadRequested()
    onReloadRequested: reload()
    function reload() {
        if (!ready || !fetchDetails || !kind || !detailBridge || pending) return;
        const options = detailOptions;
        if (!Object.keys(detailData).length) message = "";
        if (paceRefresh) requestedAt = Date.now();
        const ref = Bindings.wire(tile.sourceBinding);
        ref.entity_id = detailEntityId;
        pendingOwner = detailBridge;
        pending = pendingOwner.detailFor(reply, tile.sourceBinding.installationId, ref, kind, options);
    }
    function cancelPending() {
        const owner = pendingOwner;
        const request = pending;
        pendingOwner = null;
        pending = "";
        if (owner && request) owner.cancel(request);
    }
    function reset() {
        cancelPending();
        if (detailData !== emptyData) detailData = emptyData;
        message = ""; requestedAt = 0;
        if (ready && fetchDetails) Qt.callLater(reloadRequested);
    }
    Component.onDestruction: cancelPending()
    onDetailBridgeChanged: reset()
    onIdentityChanged: reset()
    onReadyChanged: reset()
    onFetchDetailsChanged: {
        // Pause requests without blanking a valid same-entity snapshot while
        // live video reconnects. Identity and permission changes still reset.
        cancelPending();
        if (ready && fetchDetails) Qt.callLater(reloadRequested);
    }
    DesktopDetailReply {
        id: reply
        onFinished: function(requestId, ok, payload) {
            if (!view.pending || requestId !== view.pending) return;
            if (ok) view.detailData = payload.data || view.emptyData;
            else if (payload.code !== "busy" && payload.code !== "timeout"
                     && !(view.kind === "camera" && payload.code === "snapshot_unavailable")) view.detailData = view.emptyData;
            view.message = ok ? "" : payload.message || qsTr("Details unavailable.");
            view.pendingOwner = null;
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
