import QtQuick
import QtQuick.Controls.Basic
import "controls"

Rectangle {
    id: sidebar
    objectName: "workspaceSidebar"
    required property var board
    signal closeDesktopRequested()
    signal studioRequested(Item origin)
    implicitWidth: 52
    color: Theme.sidebarBackground
    radius: 0
    border.color: Theme.separator
    enabled: !board.exiting
    function showAddMenu() {
        board.editMode = true;
        board.showWidgetMenu(addButton);
    }
    function togglePanel(page) {
        if (board.inspectorOpen && board.inspectorPage === page)
            board.inspectorOpen = false;
        else
            board.openInspector(page);
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    Column {
        id: topGroup
        objectName: "sidebarAddGroup"
        enabled: sidebar.board.profileReady
        anchors.top: parent.top
        anchors.topMargin: 8
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 4
        WhatDesktopLogo {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 32
            height: 44
            animationsEnabled: sidebar.enabled && (!sidebar.board.deferInitialLoad || sidebar.board._loadedAfterSplash)
            ToolTip.text: qsTr("WHAT Desktop")
            ToolTip.visible: hovered
            ToolTip.delay: Theme.toolTipDelay
        }
        QuietButton {
            objectName: "desktopEditButton"
            width: 40
            height: 36
            text: sidebar.board.editing ? qsTr("Done") : qsTr("Edit")
            ToolTip.text: sidebar.board.isDashboard ? qsTr("Edit Lovelace cards and move or resize widgets")
                : qsTr("Edit layout to move and resize widgets. Hold Control for temporary editing. Shift-drag or middle-drag to pan.")
            onClicked: sidebar.board.editMode = !sidebar.board.editMode
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            id: addButton
            objectName: "addWidgetButton"
            glyph: "add"
            text: qsTr("Add widget with sidebar inspector · Ctrl+Shift+A")
            checked: sidebar.board.widgetPickerOpen
            onClicked: sidebar.showAddMenu()
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            id: fullscreenAdd
            objectName: "addWidgetFullscreen"
            glyph: "add"
            // Frame the second plus with the four fullscreen corners.
            Repeater {
                model: 4
                Item {
                    required property int index
                    width: 22; height: 22
                    anchors.centerIn: parent
                    rotation: 90 * index
                    readonly property color ink: fullscreenAdd.hovered || fullscreenAdd.down ? Theme.accent : Theme.secondary
                    Rectangle { width: 6; height: 1.5; color: parent.ink }
                    Rectangle { width: 1.5; height: 6; color: parent.ink }
                }
            }
            text: qsTr("Add widget in fullscreen")
            onClicked: sidebar.studioRequested(visualFocus ? fullscreenAdd : null)
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            visible: sidebar.height >= 620 || sidebar.board.isDashboard
            objectName: "lovelaceButton"
            glyph: "dashboard"
            text: sidebar.board.isDashboard ? qsTr("Edit, copy or refresh dashboard") : qsTr("Import from Home Assistant or paste YAML")
            onClicked: sidebar.board.openLovelace()
        }
    }
    Column {
        id: navigationGroup
        objectName: "sidebarNavigationGroup"
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(topGroup.y + topGroup.height + 12, Math.min((sidebar.height - height) / 2, settingsGroup.y - height - 12))
        spacing: sidebar.height < 620 ? 2 : 4
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            objectName: "sidebarHomeButton"
            visible: !sidebar.board.isDashboard
            glyph: "home"
            text: qsTr("Return home")
            onClicked: sidebar.board.returnHome()
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            glyph: "fit"
            text: !sidebar.board.isDashboard ? qsTr("Fit board · Ctrl+0")
                : sidebar.board.widgetCount > 0 ? qsTr("Show dashboard widgets · Ctrl+0")
                : qsTr("Reset dashboard view · Ctrl+0")
            onClicked: sidebar.board.fitToWidgets()
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            glyph: "zoomIn"
            text: qsTr("Zoom in")
            enabled: sidebar.board.zoom < sidebar.board.maxZoom
            onClicked: sidebar.board.setViewZoom(sidebar.board.zoom * 1.2)
        }
        QuietButton {
            width: 40
            height: 28
            compact: true
            text: Math.round(sidebar.board.zoom * 100) + "%"
            Accessible.name: qsTr("Reset zoom")
            ToolTip.text: qsTr("Reset zoom to 100%")
            onClicked: sidebar.board.setViewZoom(1)
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            glyph: "zoomOut"
            text: qsTr("Zoom out")
            enabled: sidebar.board.zoom > sidebar.board.minZoom
            onClicked: sidebar.board.setViewZoom(sidebar.board.zoom / 1.2)
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            objectName: "tidyLayoutButton"
            visible: !sidebar.board.isDashboard
            glyph: "tidy"
            text: qsTr("Tidy layout")
            enabled: sidebar.board.editing && sidebar.board.widgetCount > 0
            onClicked: sidebar.board.tidyLayout()
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            objectName: "undoTidyButton"
            glyph: "undo"
            text: qsTr("Undo tidy layout")
            visible: sidebar.board.tidyUndo.length > 0
            enabled: sidebar.board.editing
            onClicked: sidebar.board.undoTidyLayout()
        }
    }
    Column {
        id: settingsGroup
        objectName: "sidebarSettingsGroup"
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 4
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            objectName: "sidebarProfilesButton"
            enabled: backendManager.configurationReadable
            glyph: "profiles"
            text: qsTr("Profiles")
            checked: sidebar.board.inspectorOpen && sidebar.board.inspectorPage === "profiles"
            onClicked: sidebar.togglePanel("profiles")
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            objectName: "sidebarInspectorButton"
            enabled: sidebar.board.profileReady
            glyph: "inspector"
            text: qsTr("Widget inspector · Ctrl+I")
            checked: sidebar.board.inspectorOpen && sidebar.board.inspectorPage === "widget"
            onClicked: { sidebar.board.editMode = true; sidebar.togglePanel("widget"); }
        }
        RailButton {
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            objectName: "sidebarSettingsButton"
            enabled: sidebar.board.profileReady
            glyph: "settings"
            text: qsTr("Settings")
            checked: sidebar.board.inspectorOpen && sidebar.board.inspectorPage === "settings"
            onClicked: sidebar.togglePanel("settings")
        }
        RailButton {
            objectName: "sidebarCloseDesktopButton"
            height: sidebar.height < 550 ? 26 : sidebar.height < 620 ? 30 : 36
            glyph: "close"
            text: qsTr("Close WHAT Desktop")
            onClicked: sidebar.closeDesktopRequested()
        }
    }
}
