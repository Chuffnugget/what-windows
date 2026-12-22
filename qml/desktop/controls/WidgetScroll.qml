import QtQuick
import QtQuick.Controls.Basic

ScrollView {
    id: scroll
    property bool reserveResizeHandle: true
    objectName: "widgetScroll"
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ScrollBar.vertical: ScrollBar {
        id: bar
        objectName: "widgetScrollBar"
        policy: ScrollBar.AsNeeded
        visible: scroll.contentHeight > scroll.availableHeight + 1
        parent: scroll
        x: scroll.width - width
        // Only the track needs to clear the corner grip. Keep the content at full height.
        height: Math.max(0, scroll.availableHeight - (scroll.reserveResizeHandle
            ? Theme.resizeGrip - Theme.cardBottom + Theme.spaceXs : 0))
        implicitWidth: 10
        padding: 2
        contentItem: Rectangle {
            implicitWidth: 6
            implicitHeight: Theme.controlHeight
            color: bar.pressed ? Theme.accent : Theme.outlineStrong
        }
    }
}
