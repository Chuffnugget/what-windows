import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "controls"

Item {
    id: panel
    required property var board
    readonly property var widget: board.selectedWidget
    readonly property var settings: widget && widget.settings ? widget.settings : ({})
    property bool yamlMode: false
    RowLayout {
        id: modeBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !!panel.widget
        ActionButton {
            objectName: "widgetGuiMode"
            text: qsTr("Visual editor")
            checked: !panel.yamlMode
            Layout.fillWidth: true
            onClicked: if (!yaml.item || yaml.item.applyDraft()) panel.yamlMode = false
        }
        ActionButton {
            objectName: "widgetYamlMode"
            text: qsTr("YAML")
            checked: panel.yamlMode
            Layout.fillWidth: true
            onClicked: panel.yamlMode = true
        }
    }
    Loader {
        id: yaml
        anchors.top: modeBar.bottom
        anchors.topMargin: Theme.spaceM
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        active: panel.yamlMode && !!panel.widget
        sourceComponent: WidgetYamlEditor { board: panel.board }
    }
    Text {
        font.family: Theme.fontFamily
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !panel.widget
        text: qsTr("Select a widget on the board to edit its title, size and behaviour.")
        color: Theme.muted
        font.pixelSize: Theme.fontBody
        wrapMode: Text.WordWrap
    }
    WidgetScroll {
        id: scroll
        // Bound scrolled vector icons to the viewport on the software renderer.
        layer.enabled: visible && GraphicsInfo.api === GraphicsInfo.Software
        layer.sourceRect: layer.enabled ? Theme.softwareSourceRect(scroll, Window.window?.devicePixelRatio) : Qt.rect(0, 0, 0, 0)
        background: Rectangle { visible: scroll.layer.enabled; color: Theme.canvas }
        reserveResizeHandle: false
        anchors.top: modeBar.bottom
        anchors.topMargin: Theme.spaceM
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: !!panel.widget && !panel.yamlMode
        ColumnLayout {
            width: scroll.availableWidth - 12
            spacing: 16
            Text {
                font.family: Theme.fontFamily
                text: panel.widget ? panel.board.definition(panel.widget.kind).title || panel.widget.kind : ""
                font.pixelSize: Theme.fontCaption
                color: Theme.muted
            }
            Text {
                font.family: Theme.fontFamily
                text: qsTr("Title")
                font.pixelSize: Theme.fontCaption
                color: Theme.secondary
            }
            InspectorField {
                targetId: panel.widget ? panel.widget.idKey : ""
                profileName: panel.board._activeProfileName
                objectName: "inspectorTitle"
                Layout.fillWidth: true
                text: panel.widget ? panel.widget.title : ""
                maximumLength: 1024
                onEditingFinished: if (canCommit(panel.board) && text.trim() !== panel.widget.title)
                    panel.board.updateWidgetTitle(editingTarget, text)
            }
            WidgetTemplateEditor {
                Layout.fillWidth: true
                board: panel.board
            }
            Loader {
                id: entityInspectorLoader
                Layout.fillWidth: true
                visible: active
                active: !!panel.widget && !!panel.board.definition(panel.widget.kind).editor
                source: active ? Qt.resolvedUrl(panel.board.definition(panel.widget.kind).editor) : ""
                onLoaded: {
                    item.board = panel.board;
                    item.widget = Qt.binding(() => panel.widget);
                }
            }
            Loader {
                Layout.fillWidth: true
                visible: active
                active: (panel.widget?.kind === "HaEntity" || panel.widget?.kind === "HaCamera")
                    && String(panel.settings.display?.entityId ?? "").startsWith("camera.")
                sourceComponent: ChoiceBox {
                    objectName: "cameraPreviewFps"
                    readonly property var rates: [1, 5, 10, 15, 24, 30]
                    model: rates.map(rate => rate === 1 ? qsTr("Snapshots · 1 FPS") : qsTr("Live video · %1 FPS").arg(rate))
                    currentIndex: rates.indexOf(panel.settings.cameraFps ?? 24)
                    Accessible.name: qsTr("Camera playback and frame rate")
                    onActivated: index => {
                        if (panel.widget && !panel.board.exiting)
                            panel.board.patchWidgetSettings(panel.widget.idKey, {cameraFps: rates[index]})
                    }
                }
            }
            WidgetIconEditor {
                Layout.fillWidth: true
                board: panel.board
            }
            Text {
                font.family: Theme.fontFamily
                visible: !panel.widget || !panel.board.isNavigationKind(panel.widget.kind)
                text: qsTr("Card size")
                font.pixelSize: Theme.fontCaption
                color: Theme.secondary
            }
            RowLayout {
                visible: !panel.widget || !panel.board.isNavigationKind(panel.widget.kind)
                Layout.fillWidth: true
                ChoiceBox {
                    objectName: "widgetWidthPreset"
                    Layout.fillWidth: true
                    model: [qsTr("Standard · 320"), qsTr("Wide · 480")]
                    currentIndex: panel.widget?.width === 320 ? 0 : panel.widget?.width === 480 ? 1 : -1
                    displayText: currentIndex >= 0 ? currentText
                        : panel.widget ? qsTr("Custom · %1").arg(Math.round(panel.widget.width)) : ""
                    onActivated: index => {
                        if (panel.widget && (index === 0 || index === 1))
                            panel.board.sizeSelected(index === 1 ? 480 : 320, panel.widget.height);
                    }
                    Accessible.name: qsTr("Card width")
                }
                InspectorField {
                    targetId: panel.widget ? panel.widget.idKey : ""
                    profileName: panel.board._activeProfileName
                    Layout.preferredWidth: 76
                    text: panel.widget ? Math.round(panel.widget.height) : ""
                    validator: IntValidator {
                        bottom: panel.widget ? panel.board.minimumCardHeight(panel.widget.kind) : 180
                        top: 1600
                    }
                    Accessible.name: qsTr("Card height")
                    ToolTip.text: qsTr("Height in board pixels")
                    onEditingFinished: if (canCommit(panel.board) && panel.widget && acceptableInput)
                        panel.board.sizeSelected(panel.widget.width, Number(text))
                }
            }
            Text {
                font.family: Theme.fontFamily
                text: qsTr("Position · X / Y")
                font.pixelSize: Theme.fontCaption
                color: Theme.secondary
            }
            RowLayout {
                Layout.fillWidth: true
                InspectorField {
                    targetId: panel.widget ? panel.widget.idKey : ""
                    profileName: panel.board._activeProfileName
                    Layout.fillWidth: true
                    text: panel.widget ? Math.round(panel.widget.x) : ""
                    validator: IntValidator {
                        bottom: -10000000
                        top: 10000000
                    }
                    Accessible.name: qsTr("Horizontal position")
                    onEditingFinished: if (canCommit(panel.board) && panel.widget && acceptableInput)
                        panel.board.moveSelected(Number(text), panel.widget.y)
                }
                InspectorField {
                    targetId: panel.widget ? panel.widget.idKey : ""
                    profileName: panel.board._activeProfileName
                    Layout.fillWidth: true
                    text: panel.widget ? Math.round(panel.widget.y) : ""
                    validator: IntValidator {
                        bottom: -10000000
                        top: 10000000
                    }
                    Accessible.name: qsTr("Vertical position")
                    onEditingFinished: if (canCommit(panel.board) && panel.widget && acceptableInput)
                        panel.board.moveSelected(panel.widget.x, Number(text))
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.separator
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: panel.widget && panel.widget.kind === "HomeMarker"
                spacing: 8
                Text {
                    font.family: Theme.fontFamily
                    Layout.fillWidth: true
                    text: qsTr("Home follows this marker when you move it.")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.muted
                    wrapMode: Text.WordWrap
                }

            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: panel.widget && panel.widget.kind === "JumpLink"
                spacing: 8
                Text {
                    font.family: Theme.fontFamily
                    text: qsTr("Destination")
                    font.pixelSize: Theme.fontBody
                    color: Theme.ink
                }
                Text {
                    font.family: Theme.fontFamily
                    Layout.fillWidth: true
                    text: panel.settings.targetIdKey ? panel.board.titleForWidgetId(panel.settings.targetIdKey) || qsTr("Destination no longer exists") : qsTr("No destination selected.")
                    textFormat: Text.PlainText
                    font.pixelSize: Theme.fontCaption
                    color: Theme.muted
                    wrapMode: Text.WordWrap
                }
                ActionButton {
                    text: panel.board.linkPicking ? qsTr("Cancel selection") : qsTr("Choose on board")
                    onClicked: {
                        if (panel.board.linkPicking)
                            panel.board.cancelLinkPick();
                        else
                            panel.board.beginLinkPick(panel.widget.idKey, "targetIdKey");
                    }
                }
                ActionButton {
                    text: qsTr("Clear link")
                    enabled: !!panel.settings.targetIdKey
                    onClicked: panel.board.patchWidgetSettings(panel.widget.idKey, {
                        targetIdKey: ""
                    })
                }
            }
            ColumnLayout {
                objectName: "navigationSettings"
                Layout.fillWidth: true
                visible: panel.widget && panel.board.isNavigationKind(panel.widget.kind)
                spacing: 8
                OptionCheckBox {
                    objectName: "shortcutIconOnly"
                    text: qsTr("Icon only")
                    checked: panel.settings.iconOnly === true
                    onToggled: if (panel.widget)
                        panel.board.patchWidgetSettings(panel.widget.idKey, {iconOnly: checked})
                }
                Text {
                    font.family: Theme.fontFamily
                    text: qsTr("Navigation")
                    font.pixelSize: Theme.fontBody
                    color: Theme.ink
                }
                OptionCheckBox {
                    objectName: "shortcutAnimatePan"
                    Layout.fillWidth: true
                    text: qsTr("Animate pan")
                    checked: panel.settings.panAnimated !== false
                    onClicked: if (panel.widget)
                        panel.board.patchWidgetSettings(panel.widget.idKey, {
                            panAnimated: checked
                        })
                }
                Text {
                    font.family: Theme.fontFamily
                    text: qsTr("Travel time (ms)")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.secondary
                }
                InspectorField {
                    objectName: "shortcutPanDuration"
                    targetId: panel.widget ? panel.widget.idKey : ""
                    profileName: panel.board._activeProfileName
                    Layout.fillWidth: true
                    enabled: panel.settings.panAnimated !== false
                    text: panel.board.navigationDurationFor(panel.settings)
                    validator: IntValidator {
                        bottom: 100
                        top: 3000
                    }
                    Accessible.name: qsTr("Pan travel time in milliseconds")
                    onEditingFinished: if (enabled && canCommit(panel.board) && acceptableInput)
                        panel.board.patchWidgetSettings(editingTarget, {
                            panDurationMs: Number(text)
                        })
                }
                Text {
                    font.family: Theme.fontFamily
                    Layout.fillWidth: true
                    text: qsTr("100–3000 ms. Lower values move faster.")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.muted
                    wrapMode: Text.WordWrap
                }
            }
            ActionButton {
                text: qsTr("Centre in view")
                onClicked: if (panel.widget)
                    panel.board.centerOnWidgetId(panel.widget.idKey)
            }
            ActionButton {
                text: qsTr("Remove widget")
                onClicked: if (panel.widget)
                    panel.board.requestRemoveWidget(panel.widget.idKey)
                background: Rectangle {
                    radius: Theme.cornerRadius
                    color: Theme.errorSurface
                    border.color: Theme.errorOutline
                }
            }
        }
    }
}
