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
    property alias searchText: search.text
    readonly property var matching: {
        const terms = search.text.trim().toLowerCase().split(/\s+/);
        return entries.filter(entry => {
            const group = entry.pickerCategory || entry.group;
            if (category && group !== categories[category]) return false;
            const haystack = [entry.title, entry.description, group, entry.kind].join(" ").toLowerCase();
            return terms.every(term => haystack.includes(term));
        });
    }
    readonly property var entityEntry: entries.find(e => e.kind === "HaEntity")
    readonly property var dashboardEntry: entries.find(e => e.kind === "HaLovelace")
    readonly property bool compact: width < 840
    readonly property int gap: compact ? Theme.spaceM : Theme.spaceL
    function focusSearch() { search.forceActiveFocus(Qt.ShortcutFocusReason); }
    function focusTiles() {
        if (!tiles.count) return;
        if (tiles.currentIndex < 0 || tiles.currentIndex >= tiles.count)
            tiles.currentIndex = 0;
        tiles.forceActiveFocus(Qt.TabFocusReason);
    }
    function resetFilters() {
        category = 0;
        search.clear();
        focusSearch();
    }
    function selectCategory(i) {
        category = i;
        tiles.positionViewAtBeginning();
    }
    function categoryIcon(i) {
        if (i === 0) return "mdi:view-grid-outline";
        const icons = { Desktop: "mdi:monitor", Navigation: "mdi:compass-outline", Actions: "mdi:gesture-tap-button",
            "Readings & history": "mdi:chart-line", "Controls & inputs": "mdi:tune-vertical",
            "Dates & timers": "mdi:calendar-clock", Devices: "mdi:devices" };
        return icons[categories[i]] || "mdi:shape-outline";
    }
    spacing: gap

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: gallery.visible
        onActivated: gallery.focusSearch()
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: gallery.gap
        InputField {
            id: search
            objectName: "fullscreenWidgetSearch"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            implicitHeight: 44
            placeholderText: gallery.compact ? qsTr("Search widgets") : qsTr("Search widgets, devices or actions")
            font.pixelSize: Theme.fontCard
            leftPadding: 40
            rightPadding: 38
            Accessible.name: placeholderText
            onAccepted: if (gallery.matching.length) gallery.picked(gallery.matching[tiles.currentIndex] || gallery.matching[0])
            Keys.onDownPressed: gallery.focusTiles()
            Glyph {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceM
                anchors.verticalCenter: parent.verticalCenter
                name: "mdi:magnify"
                ink: Theme.muted
            }
            AbstractButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 38
                height: 38
                visible: !!search.text
                hoverEnabled: true
                Accessible.name: qsTr("Clear search")
                onClicked: {
                    search.clear();
                    gallery.focusSearch();
                }
                contentItem: Glyph { name: "close"; ink: parent.hovered || parent.visualFocus ? Theme.accent : Theme.secondary }
                padding: 10
            }
        }
        ChoiceBox {
            visible: gallery.compact
            Layout.preferredWidth: Math.min(205, gallery.width * 0.45)
            model: gallery.categories
            currentIndex: gallery.category
            onActivated: index => gallery.selectCategory(index)
            Accessible.name: qsTr("Widget category")
        }
        ActionButton {
            objectName: "galleryImportDashboard"
            visible: !!gallery.dashboardEntry && !gallery.compact
            glyph: "mdi:view-dashboard-outline"
            text: qsTr("Import dashboard")
            implicitHeight: 44
            onClicked: gallery.picked(gallery.dashboardEntry)
        }
        ActionButton {
            objectName: "galleryBrowseEntities"
            visible: !!gallery.entityEntry && !gallery.compact
            glyph: "mdi:home-automation"
            primary: true
            text: qsTr("Home Assistant entity")
            implicitHeight: 44
            onClicked: gallery.picked(gallery.entityEntry)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 0
        spacing: gallery.gap
        ColumnLayout {
            visible: !gallery.compact
            Layout.preferredWidth: Math.min(264, Math.max(218, gallery.width * 0.19))
            Layout.maximumWidth: Layout.preferredWidth
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            spacing: Theme.spaceM
            Label {
                text: qsTr("Categories")
                color: Theme.secondary
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
            }
            ListView {
                id: categoriesPane
                objectName: "galleryCategories"
                layer.enabled: visible && GraphicsInfo.api === GraphicsInfo.Software
                layer.sourceRect: layer.enabled ? Theme.softwareSourceRect(categoriesPane, Window.window?.devicePixelRatio) : Qt.rect(0, 0, 0, 0)
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 0
                clip: true
                spacing: Theme.spaceXs
                model: gallery.categories
                currentIndex: gallery.category
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: true
                Keys.onRightPressed: gallery.focusTiles()
                Keys.onReturnPressed: gallery.selectCategory(currentIndex)
                Keys.onEnterPressed: gallery.selectCategory(currentIndex)
                Keys.onSpacePressed: gallery.selectCategory(currentIndex)
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                delegate: ItemDelegate {
                    id: filter
                    required property string modelData
                    required property int index
                    objectName: "galleryCategory" + index
                    width: categoriesPane.width - Theme.spaceS
                    height: 46
                    padding: Theme.spaceM
                    hoverEnabled: true
                    readonly property bool chosen: index === gallery.category
                    readonly property int total: !index ? gallery.entries.length
                        : gallery.entries.filter(e => (e.pickerCategory || e.group) === modelData).length
                    Accessible.name: modelData
                    Accessible.selected: chosen
                    activeFocusOnTab: false
                    onClicked: gallery.selectCategory(index)
                    background: Rectangle {
                        color: filter.chosen ? Theme.selected : filter.hovered ? Theme.hover : "transparent"
                        radius: Theme.cornerRadius
                        border.width: categoriesPane.activeFocus && filter.ListView.isCurrentItem ? 1 : 0
                        border.color: Theme.focusRing
                        Rectangle {
                            visible: filter.chosen
                            y: 11
                            width: 3
                            height: 24
                            radius: 2
                            color: Theme.accent
                        }
                    }
                    contentItem: RowLayout {
                        spacing: Theme.spaceS
                        Glyph { name: gallery.categoryIcon(filter.index); ink: filter.chosen ? Theme.accent : Theme.secondary }
                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: filter.modelData
                            color: filter.chosen ? Theme.accent : Theme.ink
                            font.pixelSize: Theme.fontCard
                            font.weight: filter.chosen ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                        }
                        Label {
                            text: String(filter.total)
                            font.pixelSize: Theme.fontCaption
                            color: filter.chosen ? Theme.accent : Theme.muted
                        }
                    }
                }
            }
        }
        Rectangle {
            visible: !gallery.compact
            Layout.fillHeight: true
            implicitWidth: 1
            color: Theme.separator
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            spacing: Theme.spaceM
            RowLayout {
                Layout.fillWidth: true
                Layout.rightMargin: Theme.spaceM
                spacing: Theme.spaceS
                Label {
                    text: search.text.trim() ? qsTr("Search results") : gallery.categories[gallery.category]
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                    color: Theme.ink
                    elide: Text.ElideRight
                    Layout.minimumWidth: 0
                }
                Label { text: String(tiles.count); color: Theme.muted; font.pixelSize: Theme.fontCard }
                Item { Layout.fillWidth: true }
                Label {
                    visible: gallery.width >= 580
                    text: qsTr("Select a widget to add and configure it")
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                }
            }
            GridView {
                id: tiles
                objectName: "widgetGallery"
                // On the software renderer Shape can escape a scrolling clip and
                // leave stale glyphs when the gallery is replaced by properties.
                layer.enabled: visible && GraphicsInfo.api === GraphicsInfo.Software
                layer.sourceRect: layer.enabled ? Theme.softwareSourceRect(tiles, Window.window?.devicePixelRatio) : Qt.rect(0, 0, 0, 0)
                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.minimumHeight: 0
                Layout.minimumWidth: 0
                clip: true
                readonly property int columns: Math.max(1, Math.floor(width / 254))
                cellWidth: Math.max(1, Math.floor((width - 2) / columns))
                cellHeight: 234 + Math.round((Theme.textScale - 1) * 66)
                boundsBehavior: Flickable.StopAtBounds
                model: gallery.matching
                onModelChanged: {
                    // The item count can still reflect the previous model during this signal.
                    currentIndex = gallery.matching.length ? 0 : -1;
                    positionViewAtBeginning();
                }
                activeFocusOnTab: count > 0
                onActiveFocusChanged: if (activeFocus && count && currentIndex < 0) currentIndex = 0
                keyNavigationEnabled: true
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Up && currentIndex < columns) {
                        gallery.focusSearch();
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Left && currentIndex % columns === 0 && !gallery.compact) {
                        categoriesPane.forceActiveFocus(Qt.TabFocusReason);
                        event.accepted = true;
                    }
                }
                Keys.onReturnPressed: if (currentItem) gallery.picked(currentItem.modelData)
                Keys.onEnterPressed: if (currentItem) gallery.picked(currentItem.modelData)
                Keys.onSpacePressed: if (currentItem) gallery.picked(currentItem.modelData)
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                delegate: ItemDelegate {
                    id: tile
                    required property var modelData
                    required property int index
                    objectName: "gallery-" + modelData.kind
                    width: tiles.cellWidth - Theme.spaceM
                    height: tiles.cellHeight - Theme.spaceM
                    hoverEnabled: true
                    padding: Theme.spaceM
                    activeFocusOnTab: false
                    readonly property bool focused: GridView.isCurrentItem && tiles.activeFocus
                    Accessible.name: modelData.title
                    Accessible.description: modelData.description
                    ToolTip.visible: (hovered || focused) && description.truncated
                    ToolTip.text: modelData.description
                    ToolTip.delay: Theme.toolTipDelay
                    onClicked: gallery.picked(modelData)
                    background: Rectangle {
                        radius: Theme.cardRadius
                        border.width: tile.focused ? 2 : 1
                        border.color: tile.focused ? Theme.focusRing : tile.hovered ? Theme.accent : Theme.outline
                        color: tile.down ? Theme.pressed : tile.hovered ? Theme.hover : Theme.surface
                        Behavior on color { ColorAnimation { duration: Theme.menuAnimations ? 110 : 0 } }
                    }
                    contentItem: ColumnLayout {
                        spacing: Theme.spaceS
                        WidgetSample {
                            entry: tile.modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 90
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spaceS
                            Label {
                                text: tile.modelData.title
                                color: Theme.ink
                                font.pixelSize: Theme.fontSection
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                elide: Text.ElideRight
                            }
                            Rectangle {
                                Layout.preferredWidth: 24
                                Layout.preferredHeight: 24
                                radius: 12
                                color: tile.focused || tile.hovered ? Theme.accent : Theme.selected
                                Glyph {
                                    anchors.centerIn: parent
                                    width: 16
                                    height: 16
                                    name: "add"
                                    ink: tile.focused || tile.hovered ? Theme.accentText : Theme.accent
                                }
                            }
                        }
                        Label {
                            id: description
                            text: tile.modelData.description
                            color: Theme.secondary
                            font.pixelSize: Theme.fontBody
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumWidth: 0
                            wrapMode: Text.Wrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                    }
                }
                ColumnLayout {
                    visible: !tiles.count
                    anchors.centerIn: parent
                    width: Math.min(300, parent.width)
                    spacing: Theme.spaceM
                    Glyph { name: "mdi:magnify"; ink: Theme.muted; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 36; Layout.preferredHeight: 36 }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("No matching widgets")
                        color: Theme.ink
                        font.pixelSize: Theme.fontSection
                        wrapMode: Text.WordWrap
                    }
                    ActionButton {
                        objectName: "galleryResetFilters"
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("Show all widgets")
                        onClicked: gallery.resetFilters()
                    }
                }
            }
        }
    }
}
