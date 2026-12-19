pragma ComponentBehavior: Bound
import QtQuick
import "../controls"
import "LovelaceLayout.js" as Engine

Item {
    id: group

    required property string mode
    required property var source
    required property var path
    required property var board
    required property string installationId
    required property bool live
    property bool reviewRequired: false
    property int depth: 0
    property var viewport: null
    property real originY: 0
    signal navigate(string path)
    signal editCard(var path)

    readonly property int gap: mode === "entities" ? Theme.spaceXs :
        ["sections", "sidebar", "masonry"].includes(mode) ? Theme.spaceL : Theme.spaceS
    readonly property LovelaceFilter currentFilter: filter.item as LovelaceFilter
    readonly property var entries: filter.active ? (currentFilter?.entries ?? []) : Engine.entries(mode, source, path)
    readonly property real headerHeight: currentFilter?.implicitHeight ?? 0
    readonly property bool retainOffscreen: {
        for (let i = 0; i < cards.count; ++i)
            if (cards.itemAt(i)?.item?.retainOffscreen) return true;
        return false;
    }
    readonly property var tracks: Engine.tracks(mode, source, entries, width, gap)
    property var layout: ({boxes: [], height: 0})
    property bool placed: false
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
    function measure() {
        const heights = [];
        for (let i = 0; i < cards.count; ++i)
            heights.push(cards.itemAt(i)?.item?.implicitHeight ?? 0);
        layout = Engine.place(mode, tracks, heights, gap, source.dense_section_placement === true);
        placed = true;
    }
    onEntriesChanged: placed = false
    onTracksChanged: Qt.callLater(measure)
    Repeater {
        id: cards
        model: group.entries
        onItemRemoved: Qt.callLater(group.measure)
        delegate: Loader {
            id: slot
            required property int index
            required property var modelData
            readonly property var box: group.layout.boxes[index]
            x: box?.x ?? 0
            y: group.headerHeight + (box?.y ?? 0)
            width: group.tracks.cells[index]?.width ?? 0
            height: box?.height ?? 0
            active: !filter.active || !!group.currentFilter?.accepts(index)
            visible: active && height > 0
            // Break the static type cycle for nested cards. The URL is constant
            // and can never be chosen by an imported type or resource directive.
            Component.onCompleted: {
                setSource(Qt.resolvedUrl("LovelaceCard.qml"), {
                    card: Qt.binding(() => slot.modelData.card),
                    path: Qt.binding(() => slot.modelData.path),
                    section: Qt.binding(() => !!slot.modelData.section),
                    board: Qt.binding(() => group.board),
                    installationId: Qt.binding(() => group.installationId),
                    live: Qt.binding(() => group.live && group.placed),
                    reviewRequired: Qt.binding(() => group.reviewRequired),
                    viewport: Qt.binding(() => group.viewport),
                    originY: Qt.binding(() => group.originY + slot.y),
                    depth: group.depth + 1
                });
            }
            onLoaded: Qt.callLater(group.measure)
            onActiveChanged: Qt.callLater(group.measure)
            Connections {
                target: slot.item
                function onImplicitHeightChanged() { Qt.callLater(group.measure); }
                function onNavigate(path) { group.navigate(path); }
                function onEditCard(path) { group.editCard(path); }
            }
        }
    }
}

