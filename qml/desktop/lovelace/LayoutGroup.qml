pragma ComponentBehavior: Bound
import QtQuick
import "../controls"
import "LovelaceLayout.js" as Engine

Item {
    id: group

    required property string mode
    required property var source
    required property var path
    property var navigationPath: path
    required property var board
    required property string installationId
    required property bool live
    property bool reviewRequired: false
    property int depth: 0
    property var viewport: null
    property real originX: 0
    property real originY: 0
    signal navigate(string path)
    signal editCard(var path)

    readonly property int gap: mode === "entities" ? Theme.spaceXs :
        ["sections", "sidebar", "masonry"].includes(mode) ? Theme.spaceL : Theme.spaceS
    readonly property LovelaceFilter currentFilter: filter.item as LovelaceFilter
    readonly property var entries: filter.active ? (currentFilter?.entries ?? []) :
        Engine.entries(mode, source, path, selector.item?.selected ?? 0)
    // Plain strings describe state rows with no custom gestures. Match them
    // by source position so open details and keyboard focus stay on their row.
    readonly property bool plainRows: !!currentFilter && mode === "entities" && depth < 32
        && source.entities instanceof Array && source.entities.every(row => typeof row === "string")
    ListModel { id: shown }
    signal syncRowsRequested()
    onSyncRowsRequested: syncRows()
    function syncRows() {
        if (!plainRows) return;
        const indices = [];
        const preview = currentFilter.editing;
        const matches = currentFilter.matches;
        for (let i = 0; i < entries.length; ++i)
            if (preview || matches[i] === true) indices.push(i);
        const keep = new Set(indices);
        const old = new Set();
        for (let i = 0; i < shown.count; ++i) old.add(shown.get(i).position);
        for (let i = 0; i < indices.length; ++i) {
            const position = indices[i];
            const row = {position};
            if (i >= shown.count) {
                shown.append(indices.slice(i).map(value => ({position: value})));
                break;
            }
            const previous = shown.get(i).position;
            if (previous === position) continue;
            // Source indices are sorted. Insert before a retained row, or
            // remove a vanished row before the next retained one. Rebind
            // only when neither identity survives at the other position.
            if (keep.has(previous)) {
                shown.insert(i, row);
            } else if (old.has(position)) {
                shown.remove(i);
                --i;
            } else if (cards.itemAt(i)?.item?.reusable) {
                shown.setProperty(i, "position", position);
            } else {
                shown.remove(i);
                shown.insert(i, row);
            }
        }
        if (shown.count > indices.length) shown.remove(indices.length, shown.count - indices.length);
        Qt.callLater(measureRequested);
    }
    function resetRows() {
        measuredTracks = null;
        if (shown.count) shown.clear();
        if (plainRows) Qt.callLater(syncRowsRequested);
    }
    onPlainRowsChanged: resetRows()
    Connections {
        target: group.plainRows ? group.currentFilter : null
        function onMatchesChanged() {
            if (!group.currentFilter?.editing) group.syncRows();
        }
        function onOffsetChanged() { group.resetRows(); }
        // A one-row page has identical bounds in Use and Edit.
        function onEditingChanged() { Qt.callLater(group.syncRowsRequested); }
    }
    // A plain row has a name and a state. Reserve their space even when the
    // control is far outside the scroll area. A visible row measures itself.
    FontMetrics {
        id: rowFont
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
    }
    readonly property int rowHeight: 2 * Theme.spaceS + Math.max(28, 2 * Math.ceil(rowFont.height) + 1)
    readonly property real headerHeight: currentFilter?.implicitHeight ?? selector.item?.implicitHeight ?? 0
    Loader {
        id: selector
        width: group.width
        active: group.mode === "tabs" || group.mode === "slides" || group.mode === "expandable"
        sourceComponent: CommunitySelector {
            mode: group.mode
            source: group.source
            choices: group.viewport?.selectorChoices ?? null
            choiceKey: choices && group.navigationPath[0] === "views" ? JSON.stringify(group.navigationPath) : ""
        }
    }
    // Read-only wrappers have no YAML edit path. Keep navigation beneath the
    // nearest real card so deleting or replacing it also clears its choices.
    function childNavigation(entry, index) {
        if (entry.path?.[0] === "views" || navigationPath[0] !== "views") return entry.path ?? [];
        const position = mode === "tabs" || mode === "slides"
            ? selector.item?.selected ?? 0 : (currentFilter?.offset ?? 0) + index;
        return navigationPath.concat("@" + mode, position);
    }
    readonly property bool retainOffscreen: {
        for (let i = 0; i < cards.count; ++i)
            if (cards.itemAt(i)?.item?.retainOffscreen) return true;
        return false;
    }
    readonly property var tracks: Engine.tracks(mode, source, entries, width, gap)
    property var layout: ({boxes: [], height: 0})
    property bool placed: false
    property var measuredTracks: null
    property var measuredHeights: []
    property int measuredGap: -1
    implicitHeight: headerHeight + layout.height
    Loader {
        id: filter
        width: group.width
        active: group.source.type === "entity-filter" && ["entities", "glance", "picture"].includes(group.mode)
        sourceComponent: LovelaceFilter {
            source: group.source
            mode: group.mode
            installationId: group.installationId
            live: group.live
            editing: !!group.board?.editing
            viewport: group.viewport
        }
    }

    // Coalesce size changes from sibling loaders before placing the next row.
    // Reading height directly from the loaded items would also measure the
    // extra space assigned by square grids and explicit grid_options.rows.
    // A parent can collapse before this event runs. Queue the signal so Qt
    // can detach the handler when it clears the Loader's QML context.
    signal measureRequested()
    onMeasureRequested: measure()
    function measure() {
        const heights = [];
        for (let i = 0; i < cards.count; ++i)
            heights.push(cards.itemAt(i)?.item?.implicitHeight ?? (plainRows ? rowHeight : 0));
        // Rotating matches can rebind many rows without moving any of them.
        // Avoid invalidating every box and viewport binding in that case.
        if (plainRows && placed && measuredTracks === tracks && gap === measuredGap
                && heights.length === measuredHeights.length
                && heights.every((value, i) => value === measuredHeights[i])) return;
        measuredTracks = plainRows ? tracks : null;
        if (plainRows) {
            measuredHeights = heights;
            measuredGap = gap;
        }
        layout = Engine.place(mode, tracks, heights, gap, source.dense_section_placement === true);
        placed = true;
    }
    onEntriesChanged: {
        placed = false;
        if (plainRows) Qt.callLater(syncRowsRequested);
    }
    onSourceChanged: resetRows()
    onInstallationIdChanged: resetRows()
    onTracksChanged: Qt.callLater(measureRequested)
    Repeater {
        id: cards
        model: group.plainRows ? shown : group.entries
        onItemRemoved: Qt.callLater(group.measureRequested)
        delegate: Loader {
            id: slot
            required property int index
            required property var modelData
            readonly property var entry: typeof modelData === "number"
                ? group.entries[modelData] ?? {card: {}} : modelData
            readonly property var box: group.layout.boxes[index]
            x: box?.x ?? 0
            y: group.headerHeight + (box?.y ?? 0)
            width: group.tracks.cells[index]?.width ?? 0
            height: box?.height ?? 0
            readonly property bool inColumn: group.viewport?.contentX === undefined
                || (group.originX + x < group.viewport.contentX + group.viewport.width
                    && group.originX + x + Math.max(1, width) > group.viewport.contentX)
            readonly property bool nearView: {
                if (!group.plainRows || !group.viewport) return true;
                if (!inColumn) return false;
                const top = group.originY + group.headerHeight
                    + (box?.height ? box.y : index * (group.rowHeight + group.gap));
                const start = group.viewport.contentY ?? 0;
                const buffer = 2 * group.rowHeight;
                return top < start + group.viewport.height + buffer
                    && top + (box?.height ?? group.rowHeight) > start - buffer;
            }
            // The child reports open details. Reading Loader.item inside the
            // active binding would make unloading the child trigger itself.
            property bool retaining: false
            active: group.plainRows ? modelData < group.entries.length && (nearView || retaining)
                : !filter.active || !!group.currentFilter?.accepts(index)
            visible: active && height > 0
            // Break the static type cycle for nested cards. The URL is constant
            // and can never be chosen by an imported type or resource directive.
            Component.onCompleted: {
                // The filter already handles visibility for plain entity rows.
                // Load their normal leaf directly, without a second condition
                // repeater or an editor shell for an empty card path.
                if (group.currentFilter && slot.entry.card.type === "entity" && group.depth < 32) {
                    slot.sourceComponent = entityRow;
                    return;
                }
                setSource(Qt.resolvedUrl("LovelaceCard.qml"), {
                    card: Qt.binding(() => slot.entry.card),
                    path: Qt.binding(() => slot.entry.path),
                    navigationPath: Qt.binding(() => group.childNavigation(slot.entry, slot.index)),
                    section: Qt.binding(() => !!slot.entry.section),
                    board: Qt.binding(() => group.board),
                    installationId: Qt.binding(() => group.installationId),
                    // In Edit a filter shows the row definitions, including hidden
                    // nonmatches. Don't acquire fresh watches for those previews.
                    live: Qt.binding(() => group.live && group.placed && !group.currentFilter?.editing),
                    reviewRequired: Qt.binding(() => group.reviewRequired),
                    viewport: Qt.binding(() => group.viewport),
                    originX: Qt.binding(() => group.originX + slot.x),
                    originY: Qt.binding(() => group.originY + slot.y),
                    depth: group.depth + 1
                });
            }
            Component {
                id: entityRow
                LovelaceLeaf {
                    card: slot.entry.card
                    statePage: group.currentFilter?.literals ? group.currentFilter : null
                    board: group.board
                    installationId: group.installationId
                    reviewRequired: group.reviewRequired
                    readonly property real rowY: group.originY + slot.y
                    readonly property bool preview: !!group.currentFilter?.editing
                    onPreviewChanged: clearInteraction()
                    onRetainOffscreenChanged: slot.retaining = retainOffscreen
                    live: group.live && group.placed && slot.inColumn && !group.currentFilter?.editing
                          && (!group.viewport || (rowY < group.viewport.contentY + group.viewport.height
                              && rowY + Math.max(1, slot.height) > group.viewport.contentY))
                }
            }
            onLoaded: Qt.callLater(group.measureRequested)
            onActiveChanged: Qt.callLater(group.measureRequested)
            Connections {
                target: slot.item
                ignoreUnknownSignals: true // A direct leaf has no editCard signal.
                function onImplicitHeightChanged() { Qt.callLater(group.measureRequested); }
                function onNavigate(path) { group.navigate(path); }
                function onEditCard(path) { group.editCard(path); }
            }
        }
    }
}

