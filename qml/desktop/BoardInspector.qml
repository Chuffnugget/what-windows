import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "controls"
import "widgets"

Rectangle {
    id: panel
    objectName: "boardInspector"
    required property var board
    property string displayedPage: board.inspectorPage
    property real reveal: 0
    readonly property bool glowActive: board.inspectorOpen && displayedPage === board.inspectorPage
    readonly property bool transitioning: slideAnimation.running
    visible: reveal > 0
    radius: 0
    border.width: 0
    Behavior on reveal {
        NumberAnimation {
            id: slideAnimation
            duration: Theme.menuAnimations ? 300 : 0
            easing.type: Easing.InOutCubic
        }
    }
    function syncPanel() {
        if (!board.inspectorOpen || board.exiting) {
            reveal = 0;
        } else if (displayedPage !== board.inspectorPage && reveal > 0) {
            reveal = 0;
        } else {
            displayedPage = board.inspectorPage;
            activatePage();
            reveal = 1;
        }
    }
    onRevealChanged: if (reveal === 0 && board.inspectorOpen && !board.exiting)
        syncPanel()
    Component.onCompleted: syncPanel()
    readonly property var pages: [
        {
            key: "widget",
            label: qsTr("Selected widget")
        },
        {
            key: "board",
            label: qsTr("Board & navigation")
        },
        {
            key: "profiles",
            label: qsTr("Profiles")
        },
        {
            key: "settings",
            label: qsTr("Appearance")
        }
    ]
    readonly property string heading: ({
            widget: qsTr("Widget"),
            board: qsTr("Board"),
            profiles: qsTr("Profiles"),
            settings: qsTr("Settings")
        })[displayedPage] || qsTr("Inspector")
    color: Theme.sidebarBackground
    enabled: !board.exiting && board.inspectorOpen && displayedPage === board.inspectorPage
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.accent
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Theme.accent
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.accent
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    function activatePage() {
        if (!board.inspectorOpen)
            return;
        for (let i = 0; i < pageLoaders.count; ++i) {
            const loader = pageLoaders.itemAt(i);
            if (loader && pages[i].key === displayedPage)
                loader.visited = true;
        }
    }
    function resetPages() {
        for (let i = 0; i < pageLoaders.count; ++i)
            pageLoaders.itemAt(i).visited = false;
        Qt.callLater(() => {
            if (!panel.board.exiting)
                panel.activatePage();
        });
    }
    Connections {
        target: backendManager
        function onProfileAboutToChange(oldName, newName) {
            panel.resetPages();
        }
    }
    Connections {
        target: panel.board
        function onInspectorOpenChanged() { panel.syncPanel(); }
        function onInspectorPageChanged() { panel.syncPanel(); }
        function onExitingChanged() { panel.syncPanel(); }
        function onProfileApplied(name) {
            panel.activatePage();
        }
    }
    MenuMotion {
        objectName: "panelMotion"
        targetItem: panelContent
        reveal: panel.reveal
        intensity: 2.8
        phasePower: 3
    }
    ColumnLayout {
        id: panelContent
        anchors.fill: parent
        anchors.margins: 16
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            Text {
                font.family: Theme.fontFamily
                objectName: "inspectorHeading"
                text: panel.heading
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
                color: Theme.ink
                Layout.fillWidth: true
            }
            QuietButton {
                glyph: "close"
                compact: true
                Accessible.name: qsTr("Close inspector")
                onClicked: panel.board.inspectorOpen = false
            }
        }
        ChoiceBox {
            id: pageChoice
            objectName: "inspectorPageChoice"
            Layout.fillWidth: true
            model: panel.pages
            textRole: "label"
            valueRole: "key"
            currentIndex: panel.pages.findIndex(page => page.key === panel.displayedPage)
            onActivated: panel.board.inspectorPage = currentValue
            Accessible.name: qsTr("Inspector section")
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.separator
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Repeater {
                id: pageLoaders
                model: panel.pages
                delegate: Loader {
                    required property var modelData
                    objectName: "inspector-" + modelData.key
                    property bool visited: false
                    anchors.fill: parent
                    visible: panel.displayedPage === modelData.key
                    active: visited
                    onVisibleChanged: if (visible)
                        visited = true
                    Component.onCompleted: if (visible)
                        visited = true
                    sourceComponent: modelData.key === "widget" ? widgetPage : modelData.key === "board" ? boardPage : modelData.key === "profiles" ? profilesPage : settingsPage
                }
            }
        }
    }
    Component {
        id: widgetPage
        WidgetInspector {
            board: panel.board
        }
    }
    Component {
        id: boardPage
        GridSettingsWidget {
            board: panel.board
            showHeading: false
        }
    }
    Component {
        id: profilesPage
        ProfilesWidget {
            board: panel.board
            showHeading: false
        }
    }
    Component {
        id: settingsPage
        SettingsWidget {
            board: panel.board
            showHeading: false
        }
    }
}
