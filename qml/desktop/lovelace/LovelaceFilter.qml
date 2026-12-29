pragma ComponentBehavior: Bound
import QtQuick
import "../controls"
import "LovelaceLayout.js" as Engine

Item {
    id: filter
    objectName: "lovelaceFilter"
    required property var source
    required property string mode
    required property string installationId
    required property bool live
    required property bool editing
    required property var viewport
    readonly property var bridge: typeof backendManager === "undefined" ? null : backendManager.homeAssistant
    // Bound both the per-home subscription set and expansion of repeated rules.
    readonly property int watchLimit: 128
    readonly property int total: source.entities instanceof Array ? source.entities.length : 0
    property int pageLimit: watchLimit
    // Edit reveals nonmatching rows too. Page the preview separately so a
    // large filter does not construct 128 full card bodies on the GUI thread.
    readonly property int previewLimit: 12
    readonly property int livePageSize: Math.min(pageLimit, Engine.filterPageSize(source, watchLimit))
    readonly property int pageSize: editing ? Math.min(previewLimit, livePageSize) : livePageSize
    property int firstRow: 0
    readonly property int page: Math.floor(firstRow / pageSize)
    readonly property int offset: page * pageSize
    readonly property bool paged: total > pageSize
    property bool paused: false
    readonly property var entries: Engine.entries(mode, Object.assign({}, source, {
        entities: total ? Array.from(source.entities).slice(offset, offset + pageSize) : []
    }), [])
    readonly property var dependencies: {
        if (!live || editing || paused) return [];
        const ids = new Map();
        for (const entry of entries)
            if (entry.conditions) Engine.collectConditions(entry.conditions, ids);
        return Array.from(ids.values());
    }
    readonly property var installation: bridge
        ? bridge.installations.find(item => item.id === installationId) || ({}) : ({})
    readonly property bool configured: !!installation.id && installation.enabled !== false
    readonly property bool online: configured && installation.connected === true && installation.supported === true
    property var feeds: []
    // The handles belong to this page. Keep their source order, including
    // duplicates and holes when a watch is waiting for capacity.
    readonly property var feedsById: new Map(feeds.map(feed => [feed.binding.entity_id, feed]))
    readonly property var literals: {
        if (mode !== "entities" || source.conditions !== undefined
                || !(source.entities instanceof Array) || !source.entities.every(id => typeof id === "string")
                || !(source.state_filter instanceof Array) || !source.state_filter.length) return null;
        const values = Array.from(source.state_filter);
        return values.every(value => typeof value === "string" || typeof value === "number")
            ? new Set(values.map(String)) : null;
    }
    readonly property var handles: literals ? entries.map(entry => feedsById.get(entry.card.entity)?.handle ?? "") : []
    property var waiting: []
    property var owner: null
    property bool ready: false
    readonly property bool incomplete: dependencies.length > watchLimit || waiting.length > 0

    // One page owns a set of nonvisual watches. No extra Item, subscription
    // bindings or Connections objects are needed for each invisible condition.
    function schedule() { Qt.callLater(evaluatePageRequested); }
    Connections {
        // A full plain page only needs one notification per delivery. Direct
        // row subscriptions still see each permission and identity change.
        target: filter.literals ? filter.owner : null
        function onReadingsChanged(home) {
            if (home === filter.installationId) filter.schedule();
        }
    }
    function release() {
        const previous = feeds;
        const manager = owner;
        waiting = [];
        feeds = [];
        owner = null;
        for (const feed of previous) {
            if (feed.direct && feed.updates) feed.updates.changed.disconnect(schedule);
            if (manager) manager.unwatch(feed.handle);
        }
    }
    function acquire(list) {
        const retained = feeds.slice();
        const missing = [];
        for (const dependency of list) {
            const binding = {entity_id: dependency.entityId, filter_watch: true,
                             remote_attributes: !!dependency.attribute};
            const attempt = owner.watch(installationId, binding);
            if (attempt.atCapacity) missing.push(dependency);
            if (!attempt.handle) continue;
            const direct = !literals;
            if (direct) attempt.updates.changed.connect(schedule);
            retained.push({binding, handle: attempt.handle, updates: attempt.updates, direct});
        }
        feeds = retained;
        waiting = missing;
        schedule();
    }
    signal retryRequested()
    onRetryRequested: retry()
    function retry() {
        if (owner && waiting.length) acquire(waiting);
    }
    signal startRequested()
    onStartRequested: start()
    function start() {
        if (!ready || owner || !bridge || !configured || !live || editing || paused) return;
        owner = bridge;
        acquire(dependencies.slice(0, watchLimit));
    }
    function restart() {
        if (!ready) return;
        release();
        invalidatePage();
        Qt.callLater(startRequested);
    }
    onBridgeChanged: restart()
    onConfiguredChanged: restart()
    onOnlineChanged: invalidatePage()
    Component.onCompleted: { ready = true; start(); }
    Component.onDestruction: { ready = false; release(); }

    // A single desktop_states packet may notify 128 separate subscriptions.
    // Evaluate the current page once after the batch. Keep only the decisions,
    // never an extra copy of a revoked reading or a previous home's rows.
    property var matches: []
    readonly property real ruleWidth: viewport?.screenWidth ?? viewport?.width ?? filter.Window.window?.width ?? 0
    readonly property real ruleHeight: viewport?.screenHeight ?? viewport?.height ?? filter.Window.window?.height ?? 0
    function invalidatePage() {
        if (matches.length) matches = [];
        Qt.callLater(evaluatePageRequested);
    }
    signal evaluatePageRequested()
    onEvaluatePageRequested: evaluatePage()
    function evaluatePage() {
        if (!ready || !live || editing || paused) return;
        const next = literals && owner ? literalMatches() : ruleMatches();
        if (next.length !== matches.length || next.some((match, i) => matches[i] !== match))
            matches = next;
    }
    function literalMatches() {
        const states = owner.filterStates(installationId, handles);
        const allowed = literals;
        return entries.map((entry, i) => {
            const value = states[i];
            return value != null && allowed.has(String(value));
        });
    }
    function ruleMatches() {
        const rows = new Map();
        for (const feed of feeds) {
            const row = owner.state(installationId, feed.binding);
            if ((online || row.local) && row.entity_id) rows.set(feed.binding.entity_id, row);
        }
        return entries.map(entry => !!entry.conditions
            && entry.conditions.every(rule => Engine.testCondition(rule, rows, ruleWidth, ruleHeight) === true));
    }
    onEntriesChanged: invalidatePage()
    onDependenciesChanged: restart()
    onRuleWidthChanged: Qt.callLater(evaluatePageRequested)
    onRuleHeightChanged: Qt.callLater(evaluatePageRequested)
    readonly property bool hasMatches: matches.some(Boolean)
    function accepts(index) {
        const entry = entries[index];
        if (!entry) return false;
        if (editing) return index < previewLimit + (mode === "picture" ? 1 : 0);
        if (paused) return false;
        // The picture is the container's background, never a matching entity.
        return entry.conditions ? matches[index] === true : source.show_empty !== false || hasMatches;
    }
    function nextPage() { if (offset + pageSize < total) firstRow = offset + pageSize; }
    function previousPage() { if (page > 0) firstRow = offset - pageSize; }
    function reset() { firstRow = 0; pageLimit = watchLimit; paused = false; }
    onSourceChanged: reset()
    onInstallationIdChanged: { restart(); reset(); }
    signal yieldCapacityRequested(home: string)
    onYieldCapacityRequested: home => yieldCapacity(home)
    function yieldCapacity(home = installationId) {
        if (home !== installationId) return;
        if (!live || editing || paused || !dependencies.length) return;
        const first = offset;
        const count = Math.min(total, pageSize);
        if (count <= 1) {
            paused = true;
            return;
        }
        pageLimit = Math.floor(count / 2);
        firstRow = first;
    }
    Connections {
        target: filter.live && !filter.editing ? filter.bridge : null
        ignoreUnknownSignals: true
        function onWatchCapacityNeeded(installation) {
            if (installation === filter.installationId) Qt.callLater(filter.yieldCapacityRequested, installation);
        }
        function onWatchCapacityAvailable(installation) {
            if (installation === filter.installationId && filter.waiting.length) Qt.callLater(filter.retryRequested);
        }
    }

    implicitHeight: pager.height + warning.height
    Item {
        id: pager
        width: parent.width
        height: filter.paged ? Theme.compactHeight + Theme.spaceS : 0
        visible: filter.paged
        ActionButton {
            id: back
            glyph: "mdi:chevron-left"
            compact: true
            Accessible.name: qsTr("Previous filter page")
            enabled: filter.page > 0
            onClicked: filter.previousPage()
        }
        Text {
            anchors.left: back.right
            anchors.right: forward.left
            height: back.height
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            color: Theme.muted
            font.family: Theme.fontFamily
            text: qsTr("%1–%2 of %3").arg(filter.offset + 1)
                .arg(Math.min(filter.total, filter.offset + filter.pageSize)).arg(filter.total)
        }
        ActionButton {
            id: forward
            anchors.right: parent.right
            glyph: "mdi:chevron-right"
            compact: true
            Accessible.name: qsTr("Next filter page")
            enabled: filter.offset + filter.pageSize < filter.total
            onClicked: filter.nextPage()
        }
    }
    Item {
        id: warning
        y: pager.height
        width: parent.width
        readonly property bool retry: filter.paused || (filter.pageSize > 1 && filter.total > 1)
        height: filter.live && !filter.editing && (filter.incomplete || filter.paused)
            ? Math.max(message.implicitHeight, retry ? adjust.height : 0) + Theme.spaceS : 0
        visible: height > 0
        Text {
            id: message
            width: Math.max(0, parent.width - (warning.retry ? adjust.width + Theme.spaceS : 0))
            wrapMode: Text.Wrap
            font.family: Theme.fontFamily
            color: Theme.warning
            text: filter.paused ? qsTr("Filter paused to keep controls available.")
                : qsTr("Partial results. Some conditions exceed the available subscriptions.")
        }
        ActionButton {
            id: adjust
            anchors.right: parent.right
            visible: warning.retry
            compact: true
            text: filter.paused ? qsTr("Retry") : qsTr("Smaller pages")
            onClicked: {
                if (filter.paused) filter.paused = false;
                else filter.yieldCapacity();
            }
        }
    }
}
