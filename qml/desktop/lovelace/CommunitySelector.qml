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
    property var choices: null
    property string choiceKey: ""
    property int selected: initialSelection()
    implicitHeight: items.length ? options.implicitHeight + Theme.spaceS : 0
    contentHeight: implicitHeight
    contentWidth: options.implicitWidth
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.HorizontalFlick
    clip: true

    function initialSelection() {
        const saved = choiceKey && choices ? choices.get(choiceKey) : null;
        if (saved?.mode === mode && saved.index < items.length && (saved.index >= 0 || expander))
            return saved.index;
        if (expander) return source.expanded === true ? 0 : -1;
        const start = source.options?.defaultTabIndex;
        return Number.isInteger(start) && start >= 0 && start < items.length ? start : 0;
    }
    function select(index) {
        selected = expander && selected === index ? -1 : index;
        if (choiceKey && choices) choices.set(choiceKey, {mode, index: selected});
    }
    signal revealSelectionRequested()
    onRevealSelectionRequested: revealSelection()
    function revealSelection() {
        const option = buttons.itemAt(selected);
        if (!option || !width) return;
        if (option.x < contentX) contentX = option.x;
        else if (option.x + option.width > contentX + width)
            contentX = Math.max(0, option.x + option.width - width);
    }
    Component.onCompleted: selected = initialSelection()
    onSourceChanged: selected = initialSelection()
    onChoiceKeyChanged: selected = initialSelection()
    onContentWidthChanged: Qt.callLater(revealSelectionRequested)
    onWidthChanged: Qt.callLater(revealSelectionRequested)
    onSelectedChanged: Qt.callLater(revealSelectionRequested)
    Row {
        id: options
        spacing: Theme.spaceXs
        Repeater {
            id: buttons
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
                onClicked: strip.select(index)
                onActiveFocusChanged: if (activeFocus)
                    strip.contentX = Math.max(0, Math.min(x, strip.contentWidth - strip.width))
            }
        }
    }
    ScrollBar.horizontal: ScrollBar {}
}
