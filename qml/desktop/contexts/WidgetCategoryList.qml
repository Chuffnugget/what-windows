import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ListView {
    id: list
    objectName: "widgetPickerList"
    required property var entries
    required property string query
    required property bool hasHome
    signal entryChosen(var entry)
    signal searchFocusRequested()

    property var openCategories: ({})
    property var foldedMatches: ({})
    readonly property bool searching: query.length > 0
    readonly property var rows: {
        const groups = new Map();
        for (const entry of entries) {
            const category = entry.pickerCategory || entry.group;
            if (!groups.has(category)) groups.set(category, []);
            groups.get(category).push(entry);
        }
        const result = [];
        for (const [category, members] of groups) {
            const expanded = searching ? !foldedMatches[category] : !!openCategories[category];
            result.push({category, expanded, count: members.length});
            if (expanded) {
                for (const entry of members) result.push({category, entry});
            }
        }
        return result;
    }
    model: rows
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: true
    highlightMoveDuration: 0
    spacing: 2
    ScrollBar.vertical: ScrollBar { id: bar; policy: ScrollBar.AsNeeded }

    onQueryChanged: {
        foldedMatches = {};
        positionViewAtBeginning();
    }
    function defaultIndex() {
        return searching ? rows.findIndex(row => !!row.entry) : (count ? 0 : -1);
    }
    function focusFromSearch() {
        if (!count) return;
        currentIndex = 0;
        forceActiveFocus(Qt.TabFocusReason);
        positionViewAtIndex(currentIndex, ListView.Contain);
    }
    function setExpanded(category, expanded) {
        const oldY = contentY - originY;
        if (searching)
            foldedMatches = Object.assign({}, foldedMatches, {[category]: !expanded});
        else
            openCategories = Object.assign({}, openCategories, {[category]: expanded});
        currentIndex = rows.findIndex(row => !row.entry && row.category === category);
        forceLayout();
        contentY = originY + Math.max(0, Math.min(oldY, contentHeight - height));
        if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain);
    }
    function activate(index) {
        const row = rows[index];
        if (!row) return;
        if (row.entry) entryChosen(row.entry);
        else setExpanded(row.category, !row.expanded);
    }
    Keys.onReturnPressed: activate(currentIndex)
    Keys.onEnterPressed: activate(currentIndex)
    Keys.onUpPressed: event => {
        if (currentIndex <= 0) searchFocusRequested();
        else event.accepted = false;
    }
    Keys.onLeftPressed: {
        const row = rows[currentIndex];
        if (!row) return;
        if (!row.entry && row.expanded) setExpanded(row.category, false);
        else if (row.entry) {
            currentIndex = rows.findIndex(header => !header.entry && header.category === row.category);
            positionViewAtIndex(currentIndex, ListView.Contain);
        }
    }
    Keys.onRightPressed: {
        const row = rows[currentIndex];
        if (row && !row.entry) {
            if (!row.expanded) setExpanded(row.category, true);
            else incrementCurrentIndex();
        }
    }

    delegate: ItemDelegate {
        id: item
        required property var modelData
        required property int index
        readonly property var entry: modelData.entry
        readonly property bool header: !entry
        readonly property string glyphName: header ? "chevronDown" : entry.icon
        objectName: header ? "pickerCategory-" + modelData.category : "pickerItem-" + entry.kind
        // The scrollbar fades and resizes when groups open. Keep the count column fixed.
        width: Math.max(0, list.width - bar.implicitWidth - Theme.spaceXs)
        height: header ? 40 : 52
        hoverEnabled: true
        leftPadding: header ? Theme.spaceM : Theme.spaceXl
        rightPadding: Theme.spaceM
        text: header ? modelData.category : entry.kind === "HomeMarker" && list.hasHome ? qsTr("Go to Home") : entry.title
        Accessible.name: text
        Accessible.description: header ? (modelData.expanded ? qsTr("Expanded") : qsTr("Collapsed")) : entry.description
        onClicked: {
            list.currentIndex = index;
            list.activate(index);
        }
        background: Rectangle {
            radius: Theme.cornerRadius
            color: item.down ? Theme.pressed : item.hovered ? Theme.hover : item.header ? Theme.field : "transparent"
            border.color: item.ListView.isCurrentItem && list.activeFocus ? Theme.accent : "transparent"
        }
        contentItem: RowLayout {
            spacing: Theme.spaceM
            Glyph {
                name: item.glyphName
                ink: item.header ? Theme.secondary : Theme.accent
                rotation: item.header && !item.modelData.expanded ? -90 : 0
                Layout.preferredWidth: item.header ? 16 : 22
                Layout.preferredHeight: Layout.preferredWidth
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 1
                Text {
                    Layout.fillWidth: true
                    text: item.text
                    textFormat: Text.PlainText
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.weight: item.header ? Font.DemiBold : Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    visible: !item.header
                    text: item.entry?.description ?? ""
                    textFormat: Text.PlainText
                    color: Theme.secondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    elide: Text.ElideRight
                    ToolTip.visible: truncated && item.hovered
                    ToolTip.delay: Theme.toolTipDelay
                    ToolTip.text: text
                }
            }
            Text {
                visible: item.header
                objectName: item.header ? "pickerCount-" + item.modelData.category : ""
                Layout.preferredWidth: 32
                horizontalAlignment: Text.AlignRight
                text: item.header ? String(item.modelData.count) : ""
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
            }
        }
    }
    Text {
        anchors.centerIn: parent
        visible: list.count === 0
        text: qsTr("No matching widgets")
        color: Theme.muted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
    }
}
