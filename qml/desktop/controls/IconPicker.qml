import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: root
    popupType: Popup.Item
    property real reveal: 0
    opacity: reveal
    enter: Transition { NumberAnimation { target: root; property: "reveal"; to: 1; duration: Theme.menuAnimations ? 220 : 0; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { target: root; property: "reveal"; to: 0; duration: Theme.menuAnimations ? 180 : 0; easing.type: Easing.InCubic } }
    MenuMotion {
        objectName: "menuMotion"
        targetItem: root.contentItem
        reveal: root.reveal
    }
    objectName: "iconPicker"
    required property var library
    property string selectedId: ""
    property color iconColor: Theme.accent
    signal chosen(string iconId)
    parent: Overlay.overlay
    width: Math.min(640, parent ? parent.width - 32 : 640)
    height: Math.min(560, parent ? parent.height - 32 : 560)
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    padding: 16
    modal: true
    dim: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    property var results: []
    function updateResults() {
        results = library.search(searchInput.text);
        grid.currentIndex = results.length ? 0 : -1;
        grid.positionViewAtBeginning();
    }
    function chooseCurrent() {
        searchDelay.stop();
        if (searchInput.activeFocus)
            updateResults();
        if (grid.currentIndex >= 0 && grid.currentIndex < results.length) {
            chosen(results[grid.currentIndex]);
            close();
        }
    }
    onAboutToShow: {
        searchInput.clear();
        updateResults();
    }
    onOpened: searchInput.forceActiveFocus()
    Connections {
        target: root.library
        function onReadyChanged() {
            if (root.visible) root.updateResults();
        }
    }
    onClosed: {
        searchDelay.stop();
        results = [];
    }
    Timer {
        id: searchDelay
        interval: 120
        onTriggered: root.updateResults()
    }
    background: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.sidebar
        border.color: Theme.accent
    }
    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            Text {
                font.family: Theme.fontFamily
                Layout.fillWidth: true
                text: qsTr("Choose an icon")
                color: Theme.ink
                font.pixelSize: Theme.fontSection
            }
            QuietButton {
                glyph: "close"
                compact: true
                Accessible.name: qsTr("Close icon picker")
                onClicked: root.close()
            }
        }
        InputField {
            id: searchInput
            objectName: "iconSearchInput"
            Layout.fillWidth: true
            placeholderText: qsTr("Search icons or paste mdi:lightbulb")
            Accessible.name: qsTr("Search icon names, aliases or IDs")
            onTextChanged: if (root.opened) searchDelay.restart()
            Keys.onReturnPressed: root.chooseCurrent()
            Keys.onEnterPressed: root.chooseCurrent()
            Keys.onDownPressed: {
                searchDelay.stop();
                root.updateResults();
                grid.forceActiveFocus();
            }
            Keys.onEscapePressed: root.close()
        }
        Text {
            font.family: Theme.fontFamily
            text: root.library.ready ? qsTr("%1 icons · MDI %2").arg(root.results.length).arg(root.library.version) : qsTr("Loading icons…")
            color: Theme.muted
            font.pixelSize: Theme.fontSmall
        }
        GridView {
            id: grid
            objectName: "iconResultsGrid"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            cellWidth: width / Math.max(2, Math.floor(width / 96))
            cellHeight: 80
            model: root.results
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            Keys.onReturnPressed: root.chooseCurrent()
            Keys.onEnterPressed: root.chooseCurrent()
            Keys.onEscapePressed: root.close()
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            delegate: Button {
                id: tile
                required property string modelData
                required property int index
                objectName: "iconTile-" + modelData
                width: grid.cellWidth - 6
                height: grid.cellHeight - 6
                padding: 6
                hoverEnabled: true
                text: modelData
                Accessible.name: modelData
                ToolTip.text: modelData
                ToolTip.visible: hovered
                ToolTip.delay: Theme.toolTipDelay
                onClicked: {
                    root.chosen(modelData);
                    root.close();
                }
                onActiveFocusChanged: if (activeFocus) grid.currentIndex = index
                background: Rectangle {
                    radius: Theme.cornerRadius
                    color: tile.down ? Theme.pressed : tile.hovered ? Theme.hover : Theme.field
                    border.color: tile.modelData === root.selectedId || tile.hovered || (grid.activeFocus && grid.currentIndex === tile.index) ? Theme.accent : Theme.separator
                }
                contentItem: ColumnLayout {
                    spacing: 4
                    Glyph {
                        name: tile.modelData
                        ink: root.iconColor
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                    }
                    Text {
                        font.family: Theme.fontFamily
                        Layout.fillWidth: true
                        text: tile.modelData.slice(4)
                        color: Theme.ink
                        font.pixelSize: Theme.fontSmall
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                    }
                }
            }
            Text {
                font.family: Theme.fontFamily
                anchors.centerIn: parent
                width: parent.width
                visible: root.library.ready && grid.count === 0
                text: qsTr("No matching icons. Brand/logo icons are not included.")
                color: Theme.muted
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }
}
