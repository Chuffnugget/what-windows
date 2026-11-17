import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

Popup {
    id: root
    objectName: "widgetPicker"
    popupType: Popup.Item
    property var board: null
    readonly property var hostWindow: board ? board.window : null
    parent: hostWindow ? hostWindow.contentItem : null
    width: Math.min(428, parent ? parent.width - 16 : 428)
    height: Math.min(implicitHeight, parent ? parent.height - 16 : implicitHeight)
    padding: 16
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    property bool glowActive: false
    property real reveal: 0
    property bool travelEnabled: false
    Behavior on x {
        enabled: root.travelEnabled && Theme.menuAnimations
        NumberAnimation { id: travelX; duration: 240; easing.type: Easing.InOutCubic }
    }
    Behavior on y {
        enabled: root.travelEnabled && Theme.menuAnimations
        NumberAnimation { id: travelY; duration: 240; easing.type: Easing.InOutCubic }
    }
    readonly property real slideOffset: placeAtPointer ? 0 : width * (1 - reveal)
    readonly property rect glowRect: {
        const point = board && parent ? board.mapFromItem(parent, x + slideOffset, y) : Qt.point(0, 0);
        return Qt.rect(point.x, point.y, width - slideOffset, height);
    }
    opacity: placeAtPointer ? reveal : 1
    Behavior on reveal {
        NumberAnimation { duration: Theme.menuAnimations ? 260 : 0; easing.type: Easing.InOutCubic }
    }
    enter: Transition { PauseAnimation { duration: Theme.menuAnimations ? 260 : 0 } }
    exit: Transition { PauseAnimation { duration: Theme.menuAnimations ? 260 : 0 } }
    onAboutToShow: {
        if (board) {
            board.closeWidgetContextMenu();
            board.menuGlowIsContext = false;
        }
        clampToWindow();
        glowActive = true;
        reveal = 1;
    }
    onAboutToHide: {
        glowActive = false;
        reveal = 0;
    }
    property bool placeAtPointer: false
    property Item sidebarAnchor: null
    property point spawnPosition: Qt.point(0, 0)
    property point worldPosition: Qt.point(0, 0)
    readonly property var catalogue: [
        {
            kind: "Performance",
            glyph: "mdi:chart-line",
            name: qsTr("Performance"),
            description: qsTr("Frame rate and rendering"),
            category: qsTr("Widget")
        },
        {
            kind: "HomeMarker",
            glyph: "mdi:home-outline",
            name: qsTr("Home"),
            description: qsTr("Return to this marker"),
            category: qsTr("Shortcut")
        },
        {
            kind: "JumpLink",
            glyph: "mdi:arrow-top-right",
            name: qsTr("Jump link"),
            description: qsTr("Go to another widget"),
            category: qsTr("Shortcut")
        }
,
        {kind: "Profiles", glyph: "mdi:layers-outline", name: qsTr("Profiles"),
         description: qsTr("Switch between Desktop layouts"), category: qsTr("Widget")}
    ]
    readonly property var filteredWidgets: {
        const words = searchInput.text.trim().toLowerCase().split(/\s+/);
        return catalogue.filter(entry => {
            const terms = (entry.name + " " + entry.description + " " + entry.category + " " + entry.kind).toLowerCase();
            return words.every(word => terms.includes(word));
        });
    }

    function clampToWindow() {
        if (!parent)
            return;
        const requested = placeAtPointer ? board.mapToItem(parent, spawnPosition.x, spawnPosition.y)
                          : sidebarAnchor ? sidebarAnchor.mapToItem(parent, 0, 0) : Qt.point(parent.width, 16);
        const left = placeAtPointer ? requested.x : board.mapToItem(parent, board.width, 0).x - width;
        x = Math.max(8, Math.min(left, parent.width - width - 8));
        y = Math.max(8, Math.min(requested.y, parent.height - height - 8));
    }

    function popup(boardX, boardY) {
        if (!board || !parent)
            return;
        board.inspectorOpen = false;
        travelEnabled = visible && placeAtPointer;
        placeAtPointer = true;
        spawnPosition = Qt.point(boardX, boardY);
        worldPosition = Qt.point((boardX + board.offsetX) / board.zoom, (boardY + board.offsetY) / board.zoom);
        sidebarAnchor = null;
        searchInput.clear();
        clampToWindow();
        open();
        Qt.callLater(clampToWindow);
    }

    function openFrom(anchor) {
        if (!board || !parent)
            return;
        travelEnabled = false;
        placeAtPointer = false;
        sidebarAnchor = anchor || null;
        searchInput.clear();
        clampToWindow();
        open();
        Qt.callLater(clampToWindow);
    }

    function activateIndex(index) {
        const entry = filteredWidgets[index];
        if (!entry || !board)
            return;
        if (placeAtPointer)
            board.addWidget(entry.kind, undefined, undefined, worldPosition);
        else
            board.addWidget(entry.kind);
        close();
    }

    onOpened: {
        clampToWindow();
        grid.currentIndex = grid.count ? 0 : -1;
        searchInput.forceActiveFocus();
    }
    onWidthChanged: if (visible)
        clampToWindow()
    onHeightChanged: if (visible)
        clampToWindow()
    onClosed: {
        travelX.stop();
        travelY.stop();
        travelEnabled = false;
        if (board && !board.inspectorOpen)
            board.forceActiveFocus();
    }

    MenuMotion {
        objectName: "menuMotion"
        targetItem: menuContent
        reveal: root.reveal
    }
    TapHandler {
        parent: root.parent
        enabled: root.visible && root.board && !root.board.exiting
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => {
            const p = eventPoint.position;
            if (p.x >= root.x && p.x <= root.x + root.width && p.y >= root.y && p.y <= root.y + root.height)
                return;
            const local = root.board.mapFromItem(root.parent, p.x, p.y);
            if (local.x >= 0 && local.y >= 0 && local.x < root.board.width && local.y < root.board.height)
                root.popup(local.x, local.y);
        }
    }
    background: Item {
        clip: true
        Rectangle {
            x: root.slideOffset
            width: parent.width - x
            height: parent.height
            radius: root.placeAtPointer ? Theme.cornerRadius : 0
            color: Theme.surface
            border.color: Theme.accent
        }
    }
    contentItem: Item {
        implicitHeight: menuContent.implicitHeight
        clip: true
        ColumnLayout {
            id: menuContent
            x: root.slideOffset
            width: parent.width
            height: parent.height
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Text {
                    font.family: Theme.fontFamily
                    Layout.fillWidth: true
                    text: qsTr("Add to board")
                    color: Theme.ink
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                }
                QuietButton {
                    compact: true
                    glyph: "close"
                    Accessible.name: qsTr("Close widget picker")
                    onClicked: root.close()
                }
            }
            InputField {
                id: searchInput
                objectName: "widgetPickerSearch"
                Layout.fillWidth: true
                placeholderText: qsTr("Find a widget or shortcut…")
                Accessible.name: qsTr("Find a widget or shortcut")
                onTextChanged: grid.currentIndex = 0
                Keys.onDownPressed: if (grid.count) {
                    grid.currentIndex = 0;
                    grid.forceActiveFocus();
                }
                Keys.onReturnPressed: root.activateIndex(grid.currentIndex)
                Keys.onEnterPressed: root.activateIndex(grid.currentIndex)
                Keys.onEscapePressed: root.close()
            }
            GridView {
                id: grid
                objectName: "widgetPickerGrid"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: count ? Math.ceil(count / 2) * cellHeight : 96
                cellWidth: width / 2
                cellHeight: 150
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.filteredWidgets
                keyNavigationEnabled: true
                Keys.onReturnPressed: root.activateIndex(currentIndex)
                Keys.onEnterPressed: root.activateIndex(currentIndex)
                Keys.onEscapePressed: root.close()
                Keys.onUpPressed: event => {
                    if (currentIndex < 2)
                        searchInput.forceActiveFocus();
                    else
                        event.accepted = false;
                }
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                delegate: Button {
                    id: tile
                    required property var modelData
                    required property int index
                    objectName: "pickerItem-" + modelData.kind
                    readonly property string glyphName: modelData.glyph
                    width: grid.cellWidth - 8
                    height: grid.cellHeight - 8
                    padding: 12
                    hoverEnabled: true
                    text: modelData.kind === "HomeMarker" && root.board.homeMarkerIdKey().length ? qsTr("Go to Home") : modelData.name
                    Accessible.description: modelData.description
                    onActiveFocusChanged: if (activeFocus)
                        grid.currentIndex = index
                    onClicked: root.activateIndex(index)
                    background: Rectangle {
                        radius: Theme.cornerRadius
                        color: tile.down ? Theme.pressed : tile.hovered ? Theme.hover : Theme.field
                        border.color: tile.hovered || tile.down || tile.visualFocus || (grid.activeFocus && grid.currentIndex === tile.index) ? Theme.accent : Theme.separator
                    }
                    contentItem: ColumnLayout {
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            Glyph {
                                name: tile.glyphName
                                ink: Theme.accent
                                Layout.preferredWidth: 28
                                Layout.preferredHeight: 28
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Text {
                                font.family: Theme.fontFamily
                                text: tile.modelData.category
                                color: Theme.muted
                                font.pixelSize: Theme.fontSmall
                            }
                        }
                        Text {
                            font.family: Theme.fontFamily
                            Layout.fillWidth: true
                            text: tile.text
                            color: Theme.ink
                            font.pixelSize: Theme.fontBody
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            font.family: Theme.fontFamily
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            text: tile.modelData.description
                            color: Theme.secondary
                            font.pixelSize: Theme.fontCaption
                            wrapMode: Text.WordWrap
                        }
                    }
                }
                Text {
                    font.family: Theme.fontFamily
                    anchors.centerIn: parent
                    visible: grid.count === 0
                    text: qsTr("No matching widgets")
                    color: Theme.muted
                    font.pixelSize: Theme.fontBody
                }
            }
        }
    }
}
