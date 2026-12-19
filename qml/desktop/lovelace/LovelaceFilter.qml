pragma ComponentBehavior: Bound
import QtQuick
import "../controls"
import "../widgets/homeassistant"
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
    readonly property int pageSize: Math.min(pageLimit, Engine.filterPageSize(source, watchLimit))
    property int page: 0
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
    readonly property bool incomplete: {
        if (dependencies.length > watchLimit) return true;
        for (let i = 0; i < feeds.count; ++i)
            if ((feeds.itemAt(i) as EntitySubscription)?.limitReached) return true;
        return false;
    }
    readonly property var readings: {
        const rows = new Map();
        for (let i = 0; i < feeds.count; ++i) {
            const feed = feeds.itemAt(i) as EntitySubscription;
            if (feed && (feed.online || feed.row.local) && feed.row.entity_id)
                rows.set(feed.binding.entityId, feed.row);
        }
        return rows;
    }
    readonly property var matches: entries.map(entry => !!entry.conditions
        && entry.conditions.every(rule => Engine.testCondition(rule, readings,
            viewport?.width ?? width, viewport?.height ?? height) === true))
    readonly property bool hasMatches: matches.some(Boolean)
    function accepts(index) {
        const entry = entries[index];
        if (!entry) return false;
        if (editing) return true;
        if (paused) return false;
        // The picture is the container's background, never a matching entity.
        return entry.conditions ? matches[index] === true : source.show_empty !== false || hasMatches;
    }
    function nextPage() { if (offset + pageSize < total) ++page; }
    function previousPage() { if (page > 0) --page; }
    function reset() { page = 0; pageLimit = watchLimit; paused = false; }
    onSourceChanged: reset()
    onInstallationIdChanged: reset()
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
        page = Math.floor(first / pageSize);
    }
    Connections {
        target: filter.live && !filter.editing ? filter.bridge : null
        ignoreUnknownSignals: true
        function onWatchCapacityNeeded(installation) {
            if (installation === filter.installationId) Qt.callLater(filter.yieldCapacity, installation);
        }
    }
    Repeater {
        id: feeds
        model: filter.dependencies.slice(0, filter.watchLimit)
        delegate: EntitySubscription {
            required property var modelData
            bridge: filter.bridge
            binding: ({installationId: filter.installationId, entityId: modelData.entityId, attribute: modelData.attribute})
            watching: filter.live && !filter.editing && !filter.paused
            filterWatch: true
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
