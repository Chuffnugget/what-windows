pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: root

    property Item backdropSource: null
    required property var manager
    required property var colourPalette
    property bool animationsEnabled: true

    spacing: Theme.spaceM
    property bool active: visible
    property string expandedIcon: ""
    property bool apps: false
    Connections {
        target: root.manager
        function onOpenRequested(appIcon) { root.showDestination(appIcon) }
    }
    onExpandedIconChanged: {
        iconExpansion.targetItem = null;
        if (expandedIcon) apps = expandedIcon.startsWith("app:");
    }
    function showDestination(appIcons) {
        if (apps === appIcons) return;
        expandedIcon = "";
        apps = appIcons;
        iconsScroll.contentItem.contentY = 0;
    }
    function addShortcut(appIcon) {
        const id = (appIcon ? manager.appIcons : manager).addDesktop();
        if (!id) return;
        expandedIcon = (appIcon ? "app:" : "tray:") + id;
        // Adding changes the model and rebuilds its delegates. Resolve the
        // stable key after layout instead of retaining a previous delegate.
        Qt.callLater(revealShortcut, expandedIcon);
    }
    function revealShortcut(key) {
        if (expandedIcon !== key || !active) return;
        for (let i = 0; i < iconRows.count; ++i) {
            const row = iconRows.itemAt(i);
            if (row?.objectName !== "managedIcon_" + key) continue;
            iconExpansion.targetItem = row;
            iconExpansion.follow(true);
            return;
        }
    }
    property ExpansionScroll iconExpansion: ExpansionScroll {
        targetItem: null
        expanded: targetItem !== null && root.expandedIcon.length > 0
    }

    onActiveChanged: {
        manager.browsing = active;
        if (!active)
            picker.close();
    }

    Component.onCompleted: manager.browsing = active

    // Sensor-browser shortcuts prefill this picker. Icons change only after confirmation.
    function openForSensor(sensorId, sensorName, appIcon, replaceDefault) {
        showDestination(appIcon);
        picker.mode = replaceDefault ? "edit" : appIcon ? "app" : "tray";
        picker.targetApp = appIcon;
        picker.targetId = "main";
        picker.initialReading = { id: sensorId, name: sensorName };
        picker.open();
    }

    component Destination: AbstractButton {
        id: destination
        required property bool appIcons
        required property string detail
        readonly property bool selected: root.apps === appIcons
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 1
        implicitHeight: Math.max(78, contentItem.implicitHeight + 2 * padding)
        padding: Theme.spaceM
        hoverEnabled: true
        Accessible.name: text
        Accessible.description: detail
        Accessible.role: Accessible.PageTab
        Accessible.selected: selected
        onClicked: root.showDestination(appIcons)
        background: Rectangle {
            color: destination.selected ? Qt.alpha(Theme.accent, 0.09)
                : destination.hovered ? Theme.hover : Theme.surface
            border.color: destination.visualFocus || destination.selected ? Theme.accent : Theme.outline
            border.width: destination.visualFocus ? 2 : 1
            radius: 7
        }
        contentItem: RowLayout {
            spacing: Theme.spaceM
            // Both previews use the same taskbar, with the destination highlighted.
            Rectangle {
                visible: destination.width > 310
                Layout.preferredWidth: 84
                Layout.preferredHeight: 46
                color: Theme.inset
                border.color: Theme.outline
                radius: 4
                Rectangle {
                    x: 1
                    y: 30
                    width: parent.width - 2
                    height: 15
                    color: Theme.button
                    Row {
                        x: 13
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Repeater {
                            model: 3
                            delegate: Rectangle {
                                width: 9
                                height: 9
                                radius: 2
                                color: destination.appIcons ? Theme.accent : Theme.outlineStrong
                            }
                        }
                    }
                    Row {
                        x: 57
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Repeater {
                            model: 3
                            delegate: Rectangle {
                                width: 5
                                height: 5
                                radius: 3
                                color: destination.appIcons ? Theme.outlineStrong : Theme.accent
                            }
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: Theme.spaceXs
                HintLabel {
                    Layout.fillWidth: true
                    text: destination.text
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                    color: destination.selected ? Theme.accent : Theme.ink
                    wrapMode: Text.WordWrap
                }
                HintLabel {
                    Layout.fillWidth: true
                    text: destination.detail
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter
        spacing: Theme.spaceM
        Destination {
            objectName: "showTaskbarApps"
            appIcons: true
            text: qsTr("App icons  ·  %1").arg(root.manager.appIcons.entries.length)
            detail: qsTr("Alongside your open apps")
        }
        Destination {
            objectName: "showSystemTray"
            appIcons: false
            text: qsTr("System tray  ·  %1").arg(root.manager.entries.length)
            detail: qsTr("Beside the Windows clock")
        }
    }

    Label {
        objectName: "taskbarDestinationError"
        textFormat: Text.PlainText
        visible: text.length > 0
        text: root.apps ? root.manager.appIcons.error : root.manager.error
        color: Theme.error
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter
        wrapMode: Text.WordWrap
    }

    HintLabel {
        objectName: "iconTextWarning"
        text: qsTr("Icons work best with 1-2 characters. Longer readings may be cut off.")
        color: Theme.muted
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter
        wrapMode: Text.WordWrap
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter

        Label {
            textFormat: Text.PlainText
            text: root.apps ? qsTr("Taskbar app icons") : qsTr("System tray icons")
            elide: Text.ElideRight
            Layout.minimumWidth: 0
            color: Theme.ink
            font.pixelSize: 18
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }

        ActionButton {
            ToolTip.text: "Choose sensor readings to show as extra icons beside the Windows clock. Home Assistant sharing is not required."
            visible: !root.apps
            text: qsTr("+ Sensor icon")
            objectName: "addTraySensor"
            enabled: root.manager.entries.length < 65

            onClicked: {
                picker.mode = "tray";
                picker.open();
            }
        }

        ActionButton {
            ToolTip.text: "Choose readings to show as separate Windows taskbar icons. They stay active while WHAT is running."
            visible: root.apps
            text: qsTr("+ Sensor icon")
            objectName: "addAppIcon"
            enabled: root.manager.appIcons.entries.length < 33

            onClicked: {
                picker.mode = "app";
                picker.open();
            }
        }

        ActionButton {
            objectName: "addDesktopTrayIcon"
            visible: !root.apps
            text: qsTr("+ Desktop shortcut")
            enabled: root.manager.desktopEnabled && root.manager.entries.length < 65
            ToolTip.text: "Add a WHAT Desktop shortcut beside the clock. Choose its click action and optionally display a sensor reading. Enable WHAT Desktop in Modules first."
            onClicked: root.addShortcut(false)
        }
        ActionButton {
            objectName: "addDesktopAppIcon"
            visible: root.apps
            text: qsTr("+ Desktop shortcut")
            enabled: root.manager.desktopEnabled && root.manager.appIcons.entries.length < 33
            ToolTip.text: "Add a separate taskbar shortcut for WHAT Desktop, with configurable artwork and click action. Enable WHAT Desktop in Modules first."
            onClicked: root.addShortcut(true)
        }
    }

    HintLabel {
        visible: !root.manager.desktopEnabled
        text: "Enable WHAT Desktop in Modules to add Desktop shortcuts."
        color: Theme.muted
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }

    TraySensorPicker {
        id: picker
        backdropSource: root.backdropSource
        manager: root.manager
    }

    DragScrollView {
        id: iconsScroll
        objectName: "taskbarIconsScroll"

        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth
        rightPadding: Theme.scrollGutter
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ScrollBar.vertical: WideScrollBar {
            parent: iconsScroll
            x: iconsScroll.width - width
            height: iconsScroll.availableHeight
        }

        ColumnLayout {
            width: iconsScroll.availableWidth
            spacing: 2

            Repeater {
                id: iconRows
                objectName: "managedIcons"
                model: (root.apps ? root.manager.appIcons.entries : root.manager.entries)
                    .map(e => Object.assign({}, e, { appIcon: root.apps }))

                delegate: Rectangle {
                    id: entry

                    required property var modelData
                    readonly property bool desktopIcon: modelData.target === "desktop"
                    readonly property var editor: modelData.appIcon ? root.manager.appIcons : root.manager
                    readonly property var reading: editor.values[modelData.id] || ({})
                    Layout.fillWidth: true
                    readonly property string key: (modelData.appIcon ? "app:" : "tray:") + modelData.id
                    objectName: "managedIcon_" + key
                    readonly property bool expanded: root.expandedIcon === key
                    implicitHeight: iconHeader.height + iconDetails.height + 1
                    color: Theme.surface

                    AbstractButton {
                        id: iconHeader
                        objectName: "iconHeader_" + entry.key
                        width: parent.width
                        height: Math.max(72, contentItem.implicitHeight + topPadding + bottomPadding)
                        padding: Theme.spaceM
                        hoverEnabled: true
                        Accessible.name: entry.modelData.name
                        Accessible.description: (entry.expanded ? "Collapse" : "Expand") + " icon settings"
                        onClicked: {
                            root.expandedIcon = entry.expanded ? "" : entry.key;
                            if (entry.expanded) {
                                root.iconExpansion.targetItem = entry;
                                root.iconExpansion.follow();
                            }
                        }
                        background: Rectangle {
                            color: iconHeader.hovered ? Theme.hover : entry.expanded ? Theme.expandedHeader : Theme.surface
                            border.width: iconHeader.visualFocus ? 1 : 0
                            border.color: Theme.accent
                        }
                        contentItem: RowLayout {
                            Image {
                                Layout.preferredWidth: 16
                                Layout.preferredHeight: 16
                                source: "qrc:/assets/chevron.svg"
                                sourceSize: Qt.size(16, 16)
                                rotation: entry.expanded ? 0 : -90
                                Behavior on rotation {
                                    NumberAnimation { duration: Theme.animationsEnabled ? Theme.timings.controls : 0 }
                                }
                            }
                            Rectangle {
                                Layout.preferredWidth: 48
                                Layout.preferredHeight: 48
                                color: Theme.separator

                                Image {
                                    anchors.fill: parent
                                    source: entry.reading.preview || ""
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                    sourceSize: Qt.size(192, 192)
                                    mipmap: true
                                }

                                ToolTip.visible: previewHover.hovered
                                ToolTip.text: entry.reading.tooltip || "Unavailable"

                                HoverHandler {
                                    id: previewHover

                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 3

                                Label {
                                    objectName: "iconTitle_" + entry.key
                                    text: entry.modelData.name + (entry.reading.module ? " · " + entry.reading.module : "")
                                    color: Theme.ink
                                    font.weight: Font.DemiBold
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    textFormat: Text.PlainText
                                    maximumLineCount: 1
                                    elide: Text.ElideRight
                                }

                                Label {
                                    objectName: "iconDetail_" + entry.key
                                    // Native tray tooltips contain a newline. Keep this list
                                    // summary on one line so it cannot paint under Remove.
                                    text: (entry.reading.tooltip || "Unavailable").replace(/[\r\n]+/g, " · ")
                                    color: Theme.muted
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    textFormat: Text.PlainText
                                    maximumLineCount: 1
                                    elide: Text.ElideRight
                                }
                            }

                            ActionButton {
                                objectName: "removeIcon_" + entry.key
                                Accessible.name: qsTr("Remove %1").arg(entry.modelData.name)
                                ToolTip.text: "Remove this extra icon from Windows and WHAT. The sensor and its Home Assistant sharing are kept."
                                visible: entry.modelData.id !== "main"
                                text: "Remove"
                                onClicked: entry.editor.remove(entry.modelData.id)
                            }
                        }

                    }

                    Item {
                        id: iconDetails
                        y: iconHeader.height
                        width: parent.width
                        property real expansion: entry.expanded ? 1 : 0
                        height: expansion * (iconEditor.implicitHeight + Theme.spaceXl)
                        clip: true
                        visible: height > 0
                        Behavior on expansion {
                            NumberAnimation {
                                duration: Theme.animationsEnabled ? Theme.timings.panels : 0
                                easing.type: Easing.OutCubic
                            }
                        }
                        ExpansionBlur {
                            target: iconEditor
                            progress: iconDetails.expansion
                        }
                        Loader {
                            id: iconEditor
                            x: Theme.spaceM
                            y: Theme.spaceM
                            width: parent.width - Theme.spaceXl
                            // Keep controls through the closing animation, then release them.
                            active: entry.expanded || iconDetails.expansion > 0
                            sourceComponent: ColumnLayout {
                                spacing: Theme.spaceM
                                InputField {
                                    visible: entry.modelData.appIcon && entry.modelData.id !== "main"
                                    Accessible.name: qsTr("App icon name")
                                    Layout.fillWidth: true
                                    text: entry.modelData.name
                                    placeholderText: "App Icon Name"
                                    onEditingFinished: entry.editor.rename(entry.modelData.id, text)
                                }

                                Label {
                                    textFormat: Text.PlainText
                                    visible: !!entry.reading.error
                                    text: entry.reading.error || ""
                                    color: Theme.error
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    visible: entry.desktopIcon
                                    Layout.fillWidth: true
                                    Label {
                                        text: "On Click"
                                        color: Theme.ink
                                    }
                                    ChoiceBox {
                                        objectName: "desktopIconAction_" + entry.key
                                        Accessible.name: qsTr("Click action for %1").arg(entry.modelData.name)
                                        Layout.fillWidth: true
                                        model: root.manager.desktopActions
                                        textRole: "name"
                                        valueRole: "id"
                                        currentIndex: root.manager.desktopActions.findIndex(a => a.id === entry.modelData.action)
                                        onActivated: entry.editor.setDesktopAction(entry.modelData.id, currentValue)
                                        ToolTip.text: "What this icon does when clicked. Its action stays the same if you change its picture to a sensor reading."
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Layout.preferredWidth: 0
                                    spacing: Theme.spaceS

                                    ActionButton {
                                        ToolTip.text: "Replace this icon with a live sensor reading. This does not change its Home Assistant sharing permissions."
                                        visible: entry.desktopIcon || entry.modelData.appIcon || entry.modelData.id === "main"
                                        text: "Choose Sensor…"

                                        onClicked: {
                                            picker.targetApp = entry.modelData.appIcon;
                                            picker.mode = "edit";
                                            picker.targetId = entry.modelData.id;
                                            picker.open();
                                        }
                                    }

                                    ActionButton {
                                        ToolTip.text: "Replace this icon with an image from your PC. You can choose a sensor again later."
                                        visible: entry.desktopIcon || entry.modelData.appIcon || entry.modelData.id === "main"
                                        text: "Choose Image…"
                                        onClicked: entry.editor.chooseImage(entry.modelData.id)
                                    }

                                    ActionButton {
                                        objectName: "restoreDesktopGrid_" + entry.key
                                        visible: entry.desktopIcon
                                        text: "Restore Grid Icon"
                                        ToolTip.text: "Use the Desktop grid artwork again. Keep this icon's click action."
                                        onClicked: entry.editor.restoreDesktopGrid(entry.modelData.id)
                                    }

                                    ActionButton {
                                        ToolTip.text: "Restore the original WHAT logo for this icon, replacing its custom image or sensor reading."
                                        visible: entry.modelData.id === "main"
                                        text: "Restore WHAT Logo"
                                        onClicked: entry.editor.restoreLogo()
                                    }

                                    ActionButton {
                                        ToolTip.text: "Choose the colour used to draw the sensor value or grid on this icon."
                                        enabled: (!entry.modelData.appIcon && entry.modelData.id !== "main" && !entry.desktopIcon)
                                            || !!entry.modelData.sensor || entry.modelData.symbol === "grid"
                                        text: entry.modelData.symbol === "grid" ? "Grid Colour…" : "Text Colour…"

                                        onClicked: {
                                            const target = entry.editor;
                                            const id = entry.modelData.id;
                                            const colour = root.colourPalette.choose(entry.modelData.foreground,
                                                "Icon Text Colour and Opacity",
                                                true);
                                            target.setColor(id, false, colour);
                                        }
                                    }

                                    ActionButton {
                                        ToolTip.text: "Choose the icon background colour and transparency. A fully transparent background leaves just the reading visible."
                                        enabled: (!entry.modelData.appIcon && entry.modelData.id !== "main" && !entry.desktopIcon)
                                            || !!entry.modelData.sensor || entry.modelData.symbol === "grid"
                                        text: "Background / Opacity…"

                                        onClicked: {
                                            const target = entry.editor;
                                            const id = entry.modelData.id;
                                            const colour = root.colourPalette.choose(entry.modelData.background,
                                                "Icon Background Colour and Opacity",
                                                true);
                                            target.setColor(id, true, colour);
                                        }
                                    }

                                    ActionButton {
                                        ToolTip.text: "Choose the font for this sensor icon. WHAT reduces the text size as needed to fit the icon."
                                        enabled: (!entry.modelData.appIcon && entry.modelData.id !== "main" && !entry.desktopIcon)
                                            || !!entry.modelData.sensor
                                        text: "Font…"
                                        onClicked: entry.editor.chooseFont(entry.modelData.id)
                                    }

                                    ActionButton {
                                        ToolTip.text: "Reset the icon text colour, background and font to WHAT defaults. Keep the chosen sensor or image."
                                        text: "Reset Style"
                                        onClicked: entry.editor.resetStyle(entry.modelData.id)
                                    }
                                }
                            }
                        }
                    }
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: Theme.separator
                    }
                }
            }

            AddListEntry {
                visible: !root.apps
                Layout.topMargin: Theme.spaceM
                title: root.manager.entries.length === 1 ? "No Sensor Icons Yet" : "Add a System Tray Icon"
                detail: "Choose a reading to show beside the Windows clock."
                buttonText: "+ System Tray Icon"
                buttonName: "addTraySensorFooter"
                canAdd: root.manager.entries.length < 65
                onClicked: {
                    picker.mode = "tray";
                    picker.open();
                }
            }

            AddListEntry {
                visible: root.apps
                title: root.manager.appIcons.entries.length === 1 ? "No Extra App Icons Yet" : "Add an App Icon"
                detail: "Show a reading or a custom image as a separate taskbar icon."
                buttonText: "+ App Icon"
                buttonName: "addAppIconFooter"
                canAdd: root.manager.appIcons.entries.length < 33
                onClicked: {
                    picker.mode = "app";
                    picker.open();
                }
            }
        }
    }

    Label {
        textFormat: Text.PlainText
        text: root.apps
            ? qsTr("%1 of 32 extra app icons. These shortcuts stay on the taskbar while WHAT is open.").arg(root.manager.appIcons.entries.length - 1)
            : qsTr("%1 of 64 extra tray icons. Windows may put new icons in the overflow beside the clock.").arg(root.manager.entries.length - 1)
        color: Theme.muted
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }
}
