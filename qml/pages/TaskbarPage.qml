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
    onExpandedIconChanged: iconExpansion.targetItem = null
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
        picker.mode = replaceDefault ? "edit" : appIcon ? "app" : "tray";
        picker.targetApp = appIcon;
        picker.targetId = "main";
        picker.initialReading = { id: sensorId, name: sensorName };
        picker.open();
    }

    Label {
        textFormat: Text.PlainText
        text: "Add sensor readings or WHAT Desktop shortcuts beside the clock or as separate app icons. You can also customise WHAT's own icons."
        color: Theme.muted
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter
        wrapMode: Text.WordWrap
    }

    Label {
        textFormat: Text.PlainText
        visible: text.length > 0
        text: root.manager.error || root.manager.appIcons.error
        color: Theme.error
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter
        wrapMode: Text.WordWrap
    }

    HintLabel {
        objectName: "iconTextWarning"
        text: "Icons work best with 1-2 characters, such as a two-digit number. You can choose any reading, but longer text or values may be difficult to read at taskbar and system tray sizes."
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
            text: "Your Icons"
            color: Theme.ink
            font.pixelSize: 18
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }

        ActionButton {
            ToolTip.text: "Choose sensor readings to show as extra icons beside the Windows clock. Home Assistant sharing is not required."
            text: "Add System Tray…"
            objectName: "addTraySensor"
            enabled: root.manager.entries.length < 65

            onClicked: {
                picker.mode = "tray";
                picker.open();
            }
        }

        ActionButton {
            ToolTip.text: "Choose readings to show as separate Windows taskbar icons. They stay active while WHAT is running."
            text: "Add App Icon…"
            objectName: "addAppIcon"
            enabled: root.manager.appIcons.entries.length < 33

            onClicked: {
                picker.mode = "app";
                picker.open();
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter
        spacing: Theme.spaceS

        ActionButton {
            objectName: "addDesktopTrayIcon"
            text: "Add Desktop System Tray Icon"
            enabled: root.manager.desktopEnabled && root.manager.entries.length < 65
            ToolTip.text: "Add a WHAT Desktop shortcut beside the clock. Choose its click action and optionally display a sensor reading. Enable WHAT Desktop in Modules first."
            onClicked: root.expandedIcon = "tray:" + root.manager.addDesktop()
        }
        ActionButton {
            objectName: "addDesktopAppIcon"
            text: "Add Desktop App Icon"
            enabled: root.manager.desktopEnabled && root.manager.appIcons.entries.length < 33
            ToolTip.text: "Add a separate taskbar shortcut for WHAT Desktop, with configurable artwork and click action. Enable WHAT Desktop in Modules first."
            onClicked: root.expandedIcon = "app:" + root.manager.appIcons.addDesktop()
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
                objectName: "managedIcons"
                model: {
                    const app = root.manager.appIcons.entries.map(e => Object.assign({}, e, {
                            appIcon: true
                        }));
                    const tray = root.manager.entries.map(e => Object.assign({}, e, {
                            appIcon: false
                        }));
                    return [app[0], tray[0]].concat(app.slice(1), tray.slice(1));
                }

                delegate: Rectangle {
                    id: entry

                    required property var modelData
                    readonly property bool desktopIcon: modelData.target === "desktop"
                    readonly property var editor: modelData.appIcon ? root.manager.appIcons : root.manager
                    readonly property var reading: editor.values[modelData.id] || ({})
                    Layout.fillWidth: true
                    readonly property string key: (modelData.appIcon ? "app:" : "tray:") + modelData.id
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
                                    text: entry.modelData.name
                                        + (entry.reading.module ? " · " + entry.reading.module : "")
                                        + (entry.modelData.id === "main"
                                        ? ""
                                        : entry.modelData.appIcon
                                        ? " · App Icon"
                                        : " · System Tray")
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
        text: (root.manager.entries.length - 1) + " / 64 extra system tray icons · " + (root.manager.appIcons.entries.length - 1) + " / 32 extra app icons. Icons run while WHAT is open. Sensor icons open this page; Desktop shortcuts use their configured click action. Remove an icon here to stop it. Windows may put system tray icons in the tray overflow."
        color: Theme.muted
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }
}
