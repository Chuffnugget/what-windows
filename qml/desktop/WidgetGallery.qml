pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "controls"

ColumnLayout {
    id: gallery
    required property var board
    signal picked(var entry)
    readonly property var entries: board.widgetCatalogue.filter(entry => !entry.page)
    readonly property var categories: [qsTr("All widgets"), ...new Set(entries.map(entry => entry.pickerCategory || entry.group))]
    property int category: 0
    readonly property var matching: {
        const terms = search.text.trim().toLowerCase().split(/\s+/);
        return entries.filter(entry => {
            const group = entry.pickerCategory || entry.group;
            if (category && group !== categories[category]) return false;
            const haystack = [entry.title, entry.description, group, entry.kind].join(" ").toLowerCase();
            return terms.every(term => haystack.includes(term));
        });
    }
    function focusSearch() { search.forceActiveFocus(); }
    spacing: Theme.spaceL
    RowLayout {
        Layout.fillWidth: true
        InputField {
            id: search
            objectName: "fullscreenWidgetSearch"
            Layout.fillWidth: true
            placeholderText: qsTr("Search widgets, devices and shortcuts")
            Accessible.name: placeholderText
            onAccepted: if (tiles.count) gallery.picked(gallery.matching[Math.max(0, tiles.currentIndex)])
            Keys.onDownPressed: if (tiles.count) tiles.forceActiveFocus(Qt.TabFocusReason)
        }
        ChoiceBox {
            visible: !categoriesPane.visible
            Layout.maximumWidth: gallery.width * 0.4
            model: gallery.categories
            currentIndex: gallery.category
            onActivated: index => gallery.category = index
            Accessible.name: qsTr("Widget category")
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: Theme.spaceL
        ListView {
            id: categoriesPane
            visible: gallery.width >= 860
            Layout.preferredWidth: 212
            Layout.fillHeight: true
            clip: true
            spacing: Theme.spaceXs
            model: gallery.categories
            currentIndex: gallery.category
            delegate: ActionButton {
                required property string modelData
                required property int index
                width: categoriesPane.width
                text: modelData
                checked: gallery.category === index
                onClicked: gallery.category = index
            }
        }
        GridView {
            id: tiles
            objectName: "widgetGallery"
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            cellWidth: Math.max(1, Math.floor((width - 14) / Math.max(1, Math.floor((width - 14) / 246))))
            cellHeight: 160
            boundsBehavior: Flickable.StopAtBounds
            model: gallery.matching
            onModelChanged: {
                currentIndex = 0;
                positionViewAtBeginning();
            }
            keyNavigationEnabled: true
            Keys.onReturnPressed: if (currentItem) gallery.picked(currentItem.modelData)
            Keys.onEnterPressed: if (currentItem) gallery.picked(currentItem.modelData)
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: tile
                required property var modelData
                required property int index
                objectName: "gallery-" + modelData.kind
                width: tiles.cellWidth - Theme.spaceS
                height: tiles.cellHeight - Theme.spaceS
                hoverEnabled: true
                padding: Theme.spaceL
                Accessible.name: modelData.title
                Accessible.description: modelData.description
                onClicked: gallery.picked(modelData)
                background: Rectangle {
                    radius: Theme.cardRadius
                    border.color: tile.hovered || (tile.GridView.isCurrentItem && tiles.activeFocus) ? Theme.accent : Theme.outline
                    color: tile.down ? Theme.pressed : tile.hovered ? Theme.hover : Theme.surface
                }
                contentItem: ColumnLayout {
                    spacing: Theme.spaceXs
                    RowLayout {
                        Glyph { name: tile.modelData.icon; ink: Theme.accent; Layout.preferredWidth: 24; Layout.preferredHeight: 24 }
                        Item { Layout.fillWidth: true }
                        Glyph { name: "add"; ink: tile.hovered ? Theme.accent : Theme.muted }
                    }
                    Label {
                        text: tile.modelData.title
                        color: Theme.ink
                        font.pixelSize: Theme.fontSection
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Label {
                        text: tile.modelData.description
                        color: Theme.secondary
                        font.pixelSize: Theme.fontBody
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: !tiles.count
                text: qsTr("No matching widgets")
                color: Theme.secondary
            }
        }
    }
}
