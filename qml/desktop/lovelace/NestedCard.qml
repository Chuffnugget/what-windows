pragma ComponentBehavior: Bound
import QtQuick

LovelaceCard {
    // Loader sets the item's parent before evaluating bindings. Keep the
    // original slot when an inactive tab moves into the off-screen pool.
    property var slot: parent
    Component.onCompleted: slot = parent
    readonly property var group: slot.layoutGroup

    card: slot.entry.card
    path: slot.entry.path
    navigationPath: group.childNavigation(slot.entry, slot.index)
    section: !!slot.entry.section
    board: group.board
    installationId: group.installationId
    // Filter previews include hidden nonmatches. Keep them unsubscribed.
    live: slot.currentTab && group.live && (group.stacked || group.placed) && !group.currentFilter?.editing
    reviewRequired: group.reviewRequired
    viewport: group.viewport
    originX: slot.currentTab ? group.originX + slot.x : 0
    originY: slot.currentTab ? group.originY + slot.y : 0
    depth: group.depth + 1
}
