pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import "../controls"
import "LovelaceLayout.js" as Engine

Flickable {
    id: strip
    required property string mode
    required property var source
    readonly property bool expander: mode === "expandable"
    readonly property var items: expander ? [source] : Engine.array(mode === "tabs" ? source.tabs : source.cards)
    property int selected: initialSelection()
    implicitHeight: items.length ? options.implicitHeight + Theme.spaceS : 0
    contentHeight: implicitHeight
    contentWidth: options.implicitWidth
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.HorizontalFlick
    clip: true

    function initialSelection() {
        if (expander) return source.expanded === true ? 0 : -1;
        const start = source.options?.defaultTabIndex;
        return Number.isInteger(start) && start >= 0 && start < items.length ? start : 0;
    }
    onSourceChanged: selected = initialSelection()
    Row {
        id: options
        spacing: Theme.spaceXs
        Repeater {
            model: strip.items
            delegate: QuietButton {
                id: option
                required property int index
                required property var modelData
                objectName: strip.expander ? "communityExpander" : "communityTab-" + index
                width: strip.expander ? strip.width : Math.min(strip.width, implicitWidth)
                checked: strip.selected === index
                text: strip.expander ? (checked ? "▾  " : "▸  ") + (modelData.title || qsTr("Details"))
                    : String(modelData?.attributes?.label || modelData?.name || modelData?.title || qsTr("Card %1").arg(index + 1))
                onClicked: strip.selected = strip.expander && checked ? -1 : index
                onActiveFocusChanged: if (activeFocus)
                    strip.contentX = Math.max(0, Math.min(x, strip.contentWidth - strip.width))
            }
        }
    }
    ScrollBar.horizontal: ScrollBar {}
}
