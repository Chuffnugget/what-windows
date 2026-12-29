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
    signal tabChanging()
    function select(index) {
        if (!expander && selected !== index) tabChanging();
        selected = expander && selected === index ? -1 : index;
        if (choiceKey && choices) choices.set(choiceKey, {mode, index: selected});
    }
    signal revealSelectionRequested()
    onRevealSelectionRequested: revealOption(buttons.itemAt(selected))
    function revealOption(option) {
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
                ToolTip.text: implicitWidth > width ? text : ""
                checked: strip.selected === index
                background: Rectangle {
                    radius: Theme.cornerRadius
                    color: option.down ? Theme.pressed : option.hovered ? Theme.hover
                        : strip.expander && (strip.source["button-background"] === "transparent"
                            || (strip.source.clear === true && !strip.source["button-background"])) ? "transparent"
                        : option.checked ? Theme.selected : "transparent"
                    border.color: option.visualFocus ? Theme.focusRing : "transparent"
                }
                text: strip.expander ? modelData.title || qsTr("Details")
                    : String(modelData?.attributes?.label || modelData?.name || modelData?.title || qsTr("Card %1").arg(index + 1))
                readonly property string tabIcon: {
                    const value = modelData?.attributes?.icon;
                    return strip.mode === "tabs" && typeof value === "string" && /^mdi:[a-z0-9-]{1,96}$/.test(value)
                        ? value : "";
                }
                leftPadding: (marker.item as Glyph)?.svgPath ? Theme.spaceM + 20 : horizontalPadding
                // Keep labels present for accessibility and unsupported icon packs.
                Loader {
                    id: marker
                    active: strip.expander || !!option.tabIcon
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    width: 16
                    height: 16
                    sourceComponent: Glyph {
                        name: strip.expander ? "chevronDown" : option.tabIcon
                        rotation: strip.expander && !option.checked ? -90 : 0
                        ink: option.checked || option.hovered ? Theme.accent : Theme.secondary
                    }
                }
                onClicked: strip.select(index)
                // A pointer press can focus a tab before release. Don't move
                // the strip under the pointer. Only reveal clipped options.
                onActiveFocusChanged: if (activeFocus && focusReason !== Qt.MouseFocusReason)
                    strip.revealOption(option)
            }
        }
    }
    ScrollBar.horizontal: ScrollBar {}
}
