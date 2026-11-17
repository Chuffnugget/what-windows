// qml/WidgetContext.qml
import QtQuick
import QtQuick.Controls.Basic
import "../controls"

ThemedMenu {
    id: root
    objectName: "widgetContextMenu"

    property var cardItem: null
    readonly property var board: cardItem ? cardItem.pickBoard : null
    property bool glowActive: false
    signal inspectRequested
    signal removeRequested
    function updateGlowRect() {
        if (!board || board.widgetContextMenu !== root || !parent)
            return;
        const point = board.mapFromItem(parent, x, y);
        board.widgetMenuGlowRect = Qt.rect(point.x, point.y, width, height);
    }
    function releaseFeedback() {
        if (board && board.widgetContextMenu === root)
            board.widgetContextMenu = null;
    }
    onAboutToShow: {
        if (board && !board.exiting) {
            cardItem.selectedRequested();
            board.activateWidgetContext(root, Qt.point(cardItem.x, cardItem.y));
            updateGlowRect();
            glowActive = true;
        }
    }
    onAboutToHide: glowActive = false
    onClosed: releaseFeedback()
    Component.onDestruction: releaseFeedback()
    onXChanged: updateGlowRect()
    onYChanged: updateGlowRect()
    onWidthChanged: updateGlowRect()
    onHeightChanged: updateGlowRect()
    background: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.surface
        border.color: Theme.accent
    }

    ThemedMenuItem {
        text: root.cardItem && root.cardItem.compactNavigation ? qsTr("Edit shortcut") : qsTr("Edit in inspector")
        onTriggered: root.inspectRequested()
    }
    ThemedMenuItem {
        visible: !root.cardItem || !root.cardItem.compactNavigation
        height: visible ? implicitHeight : 0
        text: root.cardItem && root.cardItem.collapsed ? qsTr("Expand") : qsTr("Collapse")
        onTriggered: if (root.cardItem)
            root.cardItem.toggleCollapsed()
    }
    ThemedMenuItem {
        text: qsTr("Centre in view")
        onTriggered: if (root.cardItem && root.cardItem.pickBoard)
            root.cardItem.pickBoard.centerOnWidgetId(root.cardItem.modelId)
    }
    ThemedMenuItem {
        visible: root.cardItem && root.cardItem.autoWidth
        height: visible ? implicitHeight : 0
        text: root.cardItem && root.cardItem.iconOnly ? qsTr("Show label") : qsTr("Icon only")
        onTriggered: if (root.cardItem && root.cardItem.pickBoard)
            root.cardItem.pickBoard.patchWidgetSettings(root.cardItem.modelId, {iconOnly: !root.cardItem.iconOnly})
    }
    MenuSeparator {
        contentItem: Rectangle {
            implicitHeight: 1
            color: Theme.separator
        }
    }
    ThemedMenuItem {
        text: root.cardItem && root.cardItem.compactNavigation ? qsTr("Remove shortcut") : qsTr("Remove widget")
        enabled: root.board && root.board.editing
        onTriggered: root.removeRequested()
    }

    function _clamp(v, lo, hi) {
        return Math.max(lo, Math.min(hi, v));
    }

    // host must be in the same window (e.g. Window.contentItem)
    function openAbove(targetItem, host) {
        if (!targetItem || !host)
            return;
        const p = targetItem.mapToItem(host, 0, 0);

        // Menu implicit sizes can be 0 until first show depending on style; use fallbacks
        const fallbackW = 200;
        const fallbackH = 4 * 36 + 20;

        const w = (root.implicitWidth && root.implicitWidth > 0) ? root.implicitWidth : fallbackW;
        const h = (root.implicitHeight && root.implicitHeight > 0) ? root.implicitHeight : fallbackH;

        const margin = 8;

        var x = p.x + targetItem.width - w;
        var y = p.y - h - margin;

        x = _clamp(x, margin, host.width - w - margin);
        if (y < margin)
            y = _clamp(p.y + targetItem.height + margin, margin, host.height - h - margin);

        root.parent = host;
        root.x = x;
        root.y = y;
        root.open();
    }
}
