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

    readonly property bool expanded: mode === "expandable" && selected >= 0
    readonly property var inset: Engine.padding(expanded ? source.padding : source.layout?.padding)
    readonly property int childPadding: expanded ? Engine.pixels(source["child-padding"], 0, 48) : 0
    readonly property int gap: Engine.pixels(source.gap ?? source.layout?.["grid-gap"] ?? source.layout?.gap,
        mode === "entities" ? Theme.spaceXs : ["sections", "sidebar", "masonry"].includes(mode) ? Theme.spaceL : Theme.spaceS, 96)
        + childPadding * 2
    readonly property LovelaceFilter currentFilter: filter.item as LovelaceFilter
    readonly property CommunitySelector picker: selector.item as CommunitySelector
    readonly property int selected: picker?.selected ?? 0
    // A stable model keeps a prepared tab alive across clicks. The editor
    // preview and exceptionally large selectors still use just one branch.
    readonly property bool stacked: (mode === "tabs" || mode === "slides")
        && !!viewport?.tabCache && !!picker && picker.items.length > 1 && picker.items.length <= 12
    readonly property var entries: filter.active ? (currentFilter?.entries ?? []) :
        stacked ? picker.items.map((_, i) => Engine.entries(mode, source, path, i)[0] ?? {card: null, path: []})
                : Engine.entries(mode, source, path, selected)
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
            } else if (loadedCard(i)?.reusable) {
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
    readonly property real headerHeight: currentFilter?.implicitHeight ?? picker?.implicitHeight ?? 0
    Loader {
        id: selector
        width: group.width
        active: group.mode === "tabs" || group.mode === "slides" || group.mode === "expandable"
        sourceComponent: CommunitySelector {
            mode: group.mode
            onTabChanging: if (group.board?.pageChangeStarted) group.board.pageChangeStarted()
            source: group.source
            choices: group.viewport?.selectorChoices ?? null
            choiceKey: choices && group.navigationPath[0] === "views" ? JSON.stringify(group.navigationPath) : ""
        }
    }
    // Read-only wrappers have no YAML edit path. Keep navigation beneath the
    // nearest real card so deleting or replacing it also clears its choices.
    function childNavigation(entry, index) {
        if (entry.path?.[0] === "views" || navigationPath[0] !== "views") return entry.path ?? [];
        const position = stacked ? index : mode === "tabs" || mode === "slides"
            ? selected : (currentFilter?.offset ?? 0) + index;
        return navigationPath.concat("@" + mode, position);
    }
    // Both direct entity rows and recursively loaded cards occupy a Loader.
    function loadedCard(index) {
        return (cards.itemAt(index) as Loader)?.item;
    }
    readonly property bool retainOffscreen: {
        for (const loader of cards.readyItems)
            if (loader?.item?.retainOffscreen) return true;
        return false;
    }
    readonly property real innerWidth: Math.max(0, width - inset.left - inset.right - 2 * childPadding)
    readonly property var tracks: stacked ? null : Engine.tracks(mode, source, entries, innerWidth, gap)
    property var layout: ({boxes: [], height: 0})
    property bool placed: false
    property var measuredTracks: null
    property var measuredHeights: []
    property int measuredGap: -1
    // Empty headers, badges and footers share the view's layout settings.
    // Don't give each of those empty groups its own padded row.
    readonly property real bodyHeight: stacked
        ? (cards.readyItems[selected]?.height ?? 0) : layout.height
    implicitHeight: headerHeight + (bodyHeight > 0 ? bodyHeight + inset.top + inset.bottom + 2 * childPadding : 0)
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
        if (stacked) return;
        const heights = [];
        for (let i = 0; i < cards.count; ++i)
            heights.push(loadedCard(i)?.implicitHeight ?? (plainRows ? rowHeight : 0));
        // Rotating matches can rebind many rows without moving any of them.
        // Avoid invalidating every box and viewport binding in that case.
        if (placed && measuredTracks === tracks && gap === measuredGap
                && heights.length === measuredHeights.length
                && heights.every((value, i) => value === measuredHeights[i])) return;
        measuredTracks = tracks;
        measuredHeights = heights;
        measuredGap = gap;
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
    ReadyRepeater {
        id: cards
        model: group.plainRows ? shown : group.entries
        onReadyItemsChanged: Qt.callLater(group.measureRequested)
        delegate: Loader {
            id: slot
            readonly property var layoutGroup: group
            required property int index
            required property var modelData
            readonly property var entry: typeof modelData === "number"
                ? group.entries[modelData] ?? {card: {}} : modelData
            readonly property var box: group.stacked ? null : group.layout.boxes[index]
            x: group.inset.left + group.childPadding + (box?.x ?? 0)
            y: group.headerHeight + group.inset.top + group.childPadding + (box?.y ?? 0)
            width: group.stacked ? group.innerWidth : group.tracks?.cells[index]?.width ?? 0
            height: group.stacked ? (item as Item)?.implicitHeight ?? 0 : box?.height ?? 0
            readonly property bool inColumn: !group.currentFilter || group.viewport?.contentX === undefined
                || (group.originX + x < group.viewport.contentX + group.viewport.width
                    && group.originX + x + Math.max(1, width) > group.viewport.contentX)
            readonly property bool nearView: {
                if (!group.plainRows || !group.viewport) return true;
                if (!inColumn) return false;
                const top = group.originY + group.headerHeight + group.inset.top + group.childPadding
                    + (box?.height ? box.y : index * (group.rowHeight + group.gap));
                const start = group.viewport.contentY ?? 0;
                const buffer = 2 * group.rowHeight;
                return top < start + group.viewport.height + buffer
                    && top + (box?.height ?? group.rowHeight) > start - buffer;
            }
            // The child reports open details. Reading Loader.item inside the
            // active binding would make unloading the child trigger itself.
            property bool retaining: false
            readonly property bool currentTab: !group.stacked || index === group.selected
            property LovelaceTabCache pool: null
            property bool prepared: false
            readonly property bool mayPrepare: group.stacked && group.enabled
                && !!group.viewport?.pageVisible && !group.board?.editing
            onMayPrepareChanged: {
                if (mayPrepare && entry?.card) group.viewport.tabCache.offer(slot);
                else if (!currentTab && pool?.loading === slot) {
                    // A hidden window can stop driving its incubation controller.
                    prepared = false;
                    pool.finished(slot);
                }
            }
            onCurrentTabChanged: {
                if (currentTab && pool?.slots.has(slot)) prepared = true;
                if (!currentTab && group.loadedCard(index)?.retainOffscreen) prepared = false;
                attachTab();
            }
            function attachTab() {
                // The Loader retains lifetime and sizing. Only the visible
                // branch should receive a camera transform on every frame.
                if (group.stacked && item && (currentTab || pool))
                    item.parent = currentTab ? slot : pool;
            }
            Component.onDestruction: if (pool) pool.release(slot)
            asynchronous: !currentTab
            active: group.stacked ? !!entry.card && (currentTab || prepared)
                : group.plainRows ? modelData < group.entries.length && (nearView || retaining)
                : !filter.active || !!group.currentFilter?.accepts(index)
            visible: currentTab && active && height > 0
            enabled: currentTab
            // Break the static type cycle for nested cards. The URL is constant
            // and can never be chosen by an imported type or resource directive.
            Component.onCompleted: {
                if (mayPrepare && entry.card) group.viewport.tabCache.offer(slot);
                // The filter already handles visibility for plain entity rows.
                // Load their normal leaf directly, without a second condition
                // repeater or an editor shell for an empty card path.
                if (group.currentFilter && slot.entry.card.type === "entity" && group.depth < 32) {
                    slot.sourceComponent = entityRow;
                    return;
                }
                // Using the properties overload of setSource here retains a
                // separate set of JS closures after every dashboard teardown.
                source = Qt.resolvedUrl("NestedCard.qml");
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
            onStatusChanged: if (pool && status !== Loader.Loading) pool.finished(slot)
            onLoaded: {
                if (group.stacked) attachTab();
                else Qt.callLater(group.measureRequested);
            }
            onActiveChanged: if (!group.stacked) Qt.callLater(group.measureRequested)
            Connections {
                target: slot.item
                ignoreUnknownSignals: true // A direct leaf has no editCard signal.
                function onImplicitHeightChanged() { if (!group.stacked) Qt.callLater(group.measureRequested); }
                function onNavigate(path) { group.navigate(path); }
                function onEditCard(path) { group.editCard(path); }
            }
        }
    }
}

