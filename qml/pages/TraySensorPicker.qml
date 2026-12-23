pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

// The picker is sized against the window overlay, independently of the page layout.
GlassDialog {
    id: picker
    required property var manager
    anchors.centerIn: parent
    width: Math.max(0, Math.min(820, parent.width - 48))
    height: Math.max(0, Math.min(650, parent.height - 48))

    objectName: "traySensorPicker"
    modal: true
    title: {
        if (mode === "tray")
            return "Add System Tray Icons";
        if (mode === "app")
            return "Add App Icons";
        return "Choose Icon Reading";
    }

    property string mode: "tray"
    property string targetId: "main"
    property bool targetApp: true
    readonly property int spaces: {
        if (mode === "tray")
            return 65 - picker.manager.entries.length;
        if (mode === "app")
            return 33 - picker.manager.appIcons.entries.length;
        return 1;
    }

    property var selected: ({})
    property var initialReading: ({})
    property string selectionError: ""
    onSelectedChanged: selectionError = ""
    property var collapsed: ({})
    readonly property int selectedCount: Object.keys(selected).length
    readonly property bool searching: debounce.running || picker.manager.pickerBusy

    // The manager searches off the GUI thread and publishes the picker model.
    function refresh() {
        picker.manager.searchPicker(search.text, collapsed);
    }

    onAboutToShow: {
        selectionError = "";
        selected = ({});
        const id = initialReading.id;
        if (id && spaces > 0 && !(mode === "tray" && picker.manager.entries.some(entry => entry.id === id)))
            selected = { [id]: true };
        search.text = initialReading.name || "";
        // Consume the shortcut selection so a later normal open starts unfiltered.
        initialReading = ({});
        refresh();
    }

    onOpened: search.forceActiveFocus()

    onClosed: {
        debounce.stop();
        picker.manager.closePicker();
    }

    contentItem: ColumnLayout {
        spacing: Theme.spaceM

        InputField {
            id: search

            objectName: "traySensorSearch"
            maximumLength: 512
            Layout.fillWidth: true
            placeholderText: "Search sensors, devices or modules…"
            color: Theme.ink
            selectByMouse: true

            onTextChanged: if (picker.opened)
                debounce.restart()
        }

        Timer {
            id: debounce

            interval: 180
            onTriggered: picker.refresh()
        }

        Label {
            textFormat: Text.PlainText
            text: picker.mode === "edit"
                ? "Choose one reading for this icon. Sharing with Home Assistant is not required."
                : "Select several sensors to add them together. Sharing with Home Assistant is not required."
            color: Theme.muted
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }

        ListView {
            id: tree

            objectName: "traySensorResults"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: picker.manager.pickerModel
            readonly property int firstPreview: Math.max(0, Math.floor((contentY - originY) / 42))
            readonly property int previewCount: Math.ceil(height / 42) + 1
            onFirstPreviewChanged: if (picker.manager) picker.manager.setPickerViewport(firstPreview, previewCount)
            onPreviewCountChanged: if (picker.manager) picker.manager.setPickerViewport(firstPreview, previewCount)
            Component.onCompleted: picker.manager.setPickerViewport(firstPreview, previewCount)
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            property FastWheel mouseWheel: FastWheel {
                parent: tree
                flick: tree
            }
            enabled: !picker.searching

            ScrollBar.vertical: WideScrollBar {}

            delegate: ItemDelegate {
                id: sensorRow

                required property var modelData
                width: tree.width - Theme.scrollGutter
                height: 42
                visible: !picker.manager.pickerBusy
                property bool added: picker.mode === "tray"
                    && !modelData.header
                    && picker.manager.entries.some(e => e.id === modelData.id)

                onClicked: {
                    if (modelData.header) {
                        let c = Object.assign({}, picker.collapsed);
                        c[modelData.key] = !c[modelData.key];
                        picker.collapsed = c;
                        picker.refresh();
                    } else if (!added) {
                        let chosen = Object.assign({}, picker.selected);
                        if (chosen[modelData.id])
                            delete chosen[modelData.id];
                        else if (picker.mode === "edit") {
                            chosen = ({});
                            chosen[modelData.id] = true;
                        } else if (picker.selectedCount < picker.spaces)
                            chosen[modelData.id] = true;
                        picker.selected = chosen;
                    }
                }

                background: Rectangle {
                    color: sensorRow.hovered ? Theme.hover : sensorRow.modelData.header ? Theme.surface : "transparent"
                }

                contentItem: RowLayout {
                    spacing: Theme.spaceM

                    Item {
                        Layout.preferredWidth: sensorRow.modelData.depth * 18
                    }

                    Item {
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22

                        Image {
                            anchors.centerIn: parent
                            visible: sensorRow.modelData.header
                            source: "qrc:/assets/chevron.svg"
                            sourceSize.width: 16
                            sourceSize.height: 16
                            rotation: !search.text && picker.collapsed[sensorRow.modelData.key] ? -90 : 0
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            visible: !sensorRow.modelData.header
                            width: 20
                            height: 20

                            color: Theme.field
                            border.color: Theme.outlineStrong

                            Rectangle {
                                anchors.centerIn: parent
                                width: 10
                                height: 10

                                // Rows that are already icons are greyed out, so they don't read
                                // as part of the "selected" count in the footer.
                                color: sensorRow.added ? Theme.muted : Theme.accent
                                visible: sensorRow.added || !!picker.selected[sensorRow.modelData.id]
                            }
                        }
                    }

                    Label {
                        textFormat: Text.PlainText
                        text: sensorRow.modelData.name
                        color: sensorRow.added ? Theme.muted : Theme.ink
                        font.weight: sensorRow.modelData.header ? Font.DemiBold : Font.Normal
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    Label {
                        textFormat: Text.PlainText
                        text: sensorRow.modelData.header
                            ? ""
                            : sensorRow.added
                            ? "Already added"
                            : (picker.manager.pickerPreviews[sensorRow.modelData.id] ?? sensorRow.modelData.reading)
                        color: Theme.muted
                        Layout.maximumWidth: 190
                        elide: Text.ElideRight
                    }
                }

                ToolTip.visible: hovered && !modelData.header
                ToolTip.text: modelData.label || modelData.name
            }

            Label {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: tree.count === 0 || picker.manager.pickerBusy
                text: picker.manager.pickerBusy ? "Loading sensors…" : "No matching sensors"
                color: Theme.muted
            }
        }

        RowLayout {
            Label {
                textFormat: Text.PlainText
                text: picker.selectionError || (picker.selectedCount + " selected · " + picker.spaces + " spaces available")
                color: picker.selectionError ? Theme.warning : Theme.muted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ActionButton {
                ToolTip.text: "Create an additional taskbar icon from an image on your PC instead of a sensor reading."
                visible: picker.mode === "app"
                text: "Use Custom Image…"

                onClicked: {
                    picker.manager.appIcons.addCustom();
                    picker.close();
                }
            }

            ActionButton {
                ToolTip.text: "Close this dialog without confirming the pending action."
                text: "Cancel"
                onClicked: picker.close()
            }

            ActionButton {
                ToolTip.text: "Add the selected readings to Windows icons, or use the chosen reading for the icon being edited. Home Assistant sharing is unchanged."
                objectName: "confirmTraySensors"
                primary: true
                text: picker.mode === "edit" ? "Use Selected Sensor" : "Add Selected"
                enabled: picker.selectedCount > 0 && picker.selectedCount <= picker.spaces && !picker.searching

                onClicked: {
                    const ids = Object.keys(picker.selected);
                    const valid = ids.filter(id => picker.manager.hasIconReading(id));
                    if (valid.length !== ids.length) {
                        const remaining = {};
                        for (const id of valid)
                            remaining[id] = true;
                        picker.selected = remaining;
                        picker.selectionError = "A reading was removed. Check your selection.";
                        return;
                    }
                    if (picker.mode === "tray")
                        picker.manager.addSelected(ids);
                    else if (picker.mode === "app")
                        picker.manager.appIcons.addSelected(ids);
                    else
                        (picker.targetApp ? picker.manager.appIcons : picker.manager).setSensor(picker.targetId, ids[0]);

                    picker.close();
                }
            }
        }
    }
}
