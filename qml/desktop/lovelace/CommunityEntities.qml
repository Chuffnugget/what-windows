pragma ComponentBehavior: Bound
import QtQuick
import "../controls"
import "Community.js" as Community

// A device ID or a simple domain filter is a search hint, never a grant.
// Resolve only while visible. Keep the height and release watches off screen.
Column {
    id: root
    objectName: "communityEntities"
    required property var source
    required property var board
    required property string installationId
    required property bool live
    required property bool reviewRequired
    required property var viewport
    property real originX: 0
    required property real originY
    required property int depth
    signal navigate(string path)
    readonly property var bridge: typeof backendManager === "undefined" ? null : backendManager.homeAssistant
    readonly property var site: bridge?.installations.find(entry => entry.id === installationId)
    readonly property bool connected: !!site?.connected && !!site?.supported && site?.enabled !== false
    readonly property bool permitted: !reviewRequired && !board?.editing && connected
    readonly property bool active: live && permitted
    readonly property string identity: JSON.stringify([installationId,source.device,source.domain,permitted])
    property var entities: []
    property int offset: 0
    property int total: -1
    property string error: ""
    property string pending: ""
    readonly property bool more: total > offset && offset < 128
    spacing: Theme.spaceS

    function cancel() {
        const id = pending;
        pending = "";
        if (id && bridge) bridge.cancel(id);
    }
    function reset() {
        cancel();
        total = -1;
        offset = 0;
        error = "";
        entities = [];
        Qt.callLater(loadRequested);
    }
    signal loadRequested()
    onLoadRequested: load()
    function load() {
        if (!active || pending || error || (total >= 0 && !more)) return;
        pending = source.device ? bridge.searchDevice(installationId, source.device, offset)
            : bridge.search(installationId, "", "", offset, "", source.domain);
    }
    onIdentityChanged: reset()
    onActiveChanged: {
        if (!active) cancel();
        else if (total < 0) Qt.callLater(loadRequested);
    }
    Component.onCompleted: Qt.callLater(loadRequested)
    Component.onDestruction: cancel()
    Connections {
        target: root.pending ? root.bridge : null
        function onResult(id, ok, payload) {
            if (!id || id !== root.pending) return;
            root.pending = "";
            if (!root.active) return;
            if (!ok) {
                root.error = payload.message || qsTr("Could not load shared entities.");
                return;
            }
            // An older server may ignore an unfamiliar filter. Never substitute
            // the PC's unfiltered catalogue for this device.
            if (root.source.device && payload.device_filter !== root.source.device) {
                root.error = qsTr("Update the WHAT integration to find this device’s entities.");
                return;
            }
            const rows = Community.list(payload.rows).slice(0,Math.min(25,128 - root.offset));
            const seen = new Set(root.entities);
            for (const row of rows) {
                const entity = Community.id(row?.entity_id);
                if (entity && (!root.source.domain || entity.split(".")[0] === root.source.domain))
                    seen.add(entity);
            }
            root.entities = Array.from(seen);
            root.offset += rows.length;
            root.total = rows.length ? Math.max(root.offset, Number(payload.total) || 0) : root.offset;
        }
    }
    LayoutGroup {
        width: root.width
        mode: "entities"
        source: ({type:"entities", entities:root.entities})
        path: []
        board: root.board
        installationId: root.installationId
        live: root.active
        reviewRequired: root.reviewRequired
        viewport: root.viewport
        originX: root.originX
        originY: root.originY
        depth: root.depth
        onNavigate: path => root.navigate(path)
    }
    Text {
        width: root.width
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        color: root.error ? Theme.warning : Theme.muted
        text: root.reviewRequired ? qsTr("Review the import to connect this card.")
            : root.board?.editing ? qsTr("Shared entities appear outside edit mode.")
            : !root.connected ? qsTr("Connect Home Assistant to see shared entities.")
            : root.error || (root.pending || root.total < 0 ? qsTr("Loading shared entities…")
            : !root.entities.length ? qsTr("No matching entities are shared with this PC.")
            : root.total > 128 ? qsTr("Showing up to 128 matching entities.") : "")
        visible: !!text
    }
    QuietButton {
        objectName: "communityEntitiesMore"
        visible: root.active && !root.pending && (root.more || !!root.error || root.total === 0)
        text: root.error || !root.more ? qsTr("Retry") : qsTr("Load more")
        onClicked: {
            if (root.error || !root.more) root.reset();
            else root.load();
        }
    }
}
