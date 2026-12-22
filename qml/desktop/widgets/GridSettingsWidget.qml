// qml/widgets/GridSettingsWidget.qml
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Qt.labs.platform
import "../controls"

Item {
    id: root
    property bool showHeading: true
    anchors.fill: parent

    property string friendlyName: "Grid Settings"
    property var board: null
    readonly property real minimumZoom: board ? board.minZoom : 0.3
    readonly property real maximumZoom: board ? board.maxZoom : 4

    // ---- helpers ----
    function clamp(v, lo, hi) {
        return Math.max(lo, Math.min(hi, v));
    }

    function _hex2(n) {
        const s = n.toString(16);
        return (s.length === 1) ? ("0" + s) : s;
    }

    function colorToHex(c) {
        const r = clamp(Math.round(c.r * 255), 0, 255);
        const g = clamp(Math.round(c.g * 255), 0, 255);
        const b = clamp(Math.round(c.b * 255), 0, 255);
        return "#" + _hex2(r) + _hex2(g) + _hex2(b);
    }

    function save(key, value) {
        if (!backendManager || (board && board.exiting))
            return;
        console.log("[GridSettingsWidget] save", key, "=", value);
        backendManager.saveSetting(key, value);
    }

    // ---- cached settings ----
    property bool snapToGrid: backendManager ? (backendManager.loadSetting("board.snapToGrid", true) ? true : false) : true
    property int gridSize: backendManager ? Number(backendManager.loadSetting("board.gridSize", 20)) : 20
    property real defaultZoom: normalizedZoom(backendManager ? backendManager.loadSetting("board.defaultZoom", 1.0) : 1.0)
    function normalizedZoom(value) {
        const parsed = Number(value);
        return isFinite(parsed) ? clamp(parsed, minimumZoom, maximumZoom) : 1;
    }

    property bool smoothZoom: backendManager ? (backendManager.loadSetting("board.smoothZoom", false) ? true : false) : false
    property int smoothZoomMs: backendManager ? Number(backendManager.loadSetting("board.smoothZoomMs", 90)) : 90
    property real zoomSensitivity: backendManager ? Number(backendManager.loadSetting("board.zoomSensitivity", 1.0)) : 1.0

    property bool zoomCoalesceWheel: backendManager ? (backendManager.loadSetting("board.zoomCoalesceWheel", true) ? true : false) : true
    property bool zoomHideHudWhileZooming: backendManager ? (backendManager.loadSetting("board.zoomHideHudWhileZooming", false) ? true : false) : false

    // Grid colours (hex + alpha)
    property string minorHex: backendManager ? backendManager.loadSetting("board.gridMinorHex", "#16212b").toString() : "#16212b"
    property real minorAlpha: backendManager ? Number(backendManager.loadSetting("board.gridMinorAlpha", 1.0)) : 1.0

    property string majorHex: backendManager ? backendManager.loadSetting("board.gridMajorHex", "#273343").toString() : "#273343"
    property real majorAlpha: backendManager ? Number(backendManager.loadSetting("board.gridMajorAlpha", 1.0)) : 1.0
    readonly property color minorRgb: minorHex
    readonly property color majorRgb: majorHex

    Connections {
        target: backendManager
        function onSettingsChanged(key, value) {
            if (key === "board.snapToGrid")
                snapToGrid = (value ? true : false);
            else if (key === "board.gridSize")
                gridSize = Number(value);
            else if (key === "board.defaultZoom")
                defaultZoom = root.normalizedZoom(value);
            else if (key === "board.smoothZoom")
                smoothZoom = (value ? true : false);
            else if (key === "board.smoothZoomMs")
                smoothZoomMs = Number(value);
            else if (key === "board.zoomSensitivity")
                zoomSensitivity = Number(value);
            else if (key === "board.zoomCoalesceWheel")
                zoomCoalesceWheel = (value ? true : false);
            else if (key === "board.zoomHideHudWhileZooming")
                zoomHideHudWhileZooming = (value ? true : false);
            else if (key === "board.gridMinorHex")
                minorHex = String(value);
            else if (key === "board.gridMinorAlpha")
                minorAlpha = Number(value);
            else if (key === "board.gridMajorHex")
                majorHex = String(value);
            else if (key === "board.gridMajorAlpha")
                majorAlpha = Number(value);

            // Keep sliders synced if settings change externally
            if (!minorAlphaSlider.pressed)
                minorAlphaSlider.value = clamp(minorAlpha, 0, 1);
            if (!majorAlphaSlider.pressed)
                majorAlphaSlider.value = clamp(majorAlpha, 0, 1);
            if (!smoothMsSlider.pressed)
                smoothMsSlider.value = smoothZoomMs;
            if (!sensSlider.pressed)
                sensSlider.value = zoomSensitivity;
        }
    }

    // ---- dialogs ----
    ColorDialog {
        id: minorDialog
        objectName: "minorLineColorDialog"
        title: "Pick minor line colour"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: {
            minorHex = colorToHex(color);
            save("board.gridMinorHex", minorHex);
            save("board.gridMinorAlpha", color.a);
        }
    }
    ColorDialog {
        id: majorDialog
        objectName: "majorLineColorDialog"
        title: "Pick major line colour"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: {
            majorHex = colorToHex(color);
            save("board.gridMajorHex", majorHex);
            save("board.gridMajorAlpha", color.a);
        }
    }

    function _applyGridSize() {
        const v = Math.max(1, Number(gridSizeInput.text));
        gridSize = v;
        gridSizeInput.text = String(v);
        save("board.gridSize", v);
    }

    function _applyDefaultZoom() {
        const v = normalizedZoom(defaultZoomInput.text);
        defaultZoom = v;
        defaultZoomInput.text = String(v);
        save("board.defaultZoom", v);
    }

    WidgetScroll {
        id: widgetScroll
        anchors.fill: parent
        ColumnLayout {
            width: widgetScroll.availableWidth - 12
            spacing: Theme.spaceM

            Text {
                font.family: Theme.fontFamily
                visible: root.showHeading
                text: qsTr("Grid settings")
                color: Theme.ink
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
            }

            Rectangle {
                visible: root.showHeading
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.separator
            }

            // --- Grid behaviour ---
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    font.family: Theme.fontFamily
                    text: "Grid"
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                OptionCheckBox {
                    text: "Snap to grid"
                    checked: root.snapToGrid
                    onToggled: {
                        root.snapToGrid = checked;
                        root.save("board.snapToGrid", checked);
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceS

                    Text {
                        font.family: Theme.fontFamily
                        text: "Grid size"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    InputField {
                        Accessible.name: qsTr("Grid size in pixels")
                        id: gridSizeInput
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.controlHeight
                        text: String(root.gridSize)
                        validator: IntValidator {
                            bottom: 1
                            top: 2000
                        }
                        onEditingFinished: root._applyGridSize()
                        Keys.onReturnPressed: root._applyGridSize()
                        Keys.onEnterPressed: root._applyGridSize()
                    }

                    ActionButton {
                        Layout.preferredWidth: 72
                        text: qsTr("Apply")
                        onClicked: root._applyGridSize()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.separator
            }

            // --- Zoom / performance ---
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    font.family: Theme.fontFamily
                    text: "Zoom"
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceS

                    Text {
                        font.family: Theme.fontFamily
                        text: "Default zoom"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    InputField {
                        Accessible.name: qsTr("Default zoom")
                        id: defaultZoomInput
                        objectName: "defaultZoomInput"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.controlHeight
                        text: String(root.defaultZoom)
                        validator: DoubleValidator {
                            bottom: root.minimumZoom
                            top: root.maximumZoom
                            decimals: 2
                        }
                        onEditingFinished: root._applyDefaultZoom()
                        Keys.onReturnPressed: root._applyDefaultZoom()
                        Keys.onEnterPressed: root._applyDefaultZoom()
                    }

                    ActionButton {
                        Layout.preferredWidth: 72
                        text: qsTr("Apply")
                        onClicked: root._applyDefaultZoom()
                    }
                }

                OptionCheckBox {
                    text: "Smooth zoom (wheel)"
                    checked: root.smoothZoom
                    onToggled: {
                        root.smoothZoom = checked;
                        root.save("board.smoothZoom", checked);
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceS
                    enabled: root.smoothZoom
                    opacity: enabled ? 1.0 : 0.5

                    Text {
                        font.family: Theme.fontFamily
                        text: "Smooth ms"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    ValueSlider {
                        Accessible.name: qsTr("Smooth zoom duration in milliseconds")
                        id: smoothMsSlider
                        Layout.fillWidth: true
                        from: 10
                        to: 400
                        stepSize: 1
                        value: root.smoothZoomMs

                        onMoved: root.smoothZoomMs = Math.round(value)

                        onPressedChanged: {
                            if (!pressed) {
                                root.smoothZoomMs = Math.round(value);
                                root.save("board.smoothZoomMs", root.smoothZoomMs);
                            }
                        }
                    }

                    Text {
                        font.family: Theme.fontFamily
                        text: String(root.smoothZoomMs)
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 44
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceS

                    Text {
                        font.family: Theme.fontFamily
                        text: "Sensitivity"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    ValueSlider {
                        Accessible.name: qsTr("Zoom sensitivity")
                        id: sensSlider
                        Layout.fillWidth: true
                        from: 0.25
                        to: 3.0
                        stepSize: 0.05
                        value: root.zoomSensitivity

                        onMoved: root.zoomSensitivity = Math.round(value * 100) / 100

                        onPressedChanged: {
                            if (!pressed) {
                                root.zoomSensitivity = Math.round(value * 100) / 100;
                                root.save("board.zoomSensitivity", root.zoomSensitivity);
                            }
                        }
                    }

                    Text {
                        font.family: Theme.fontFamily
                        text: root.zoomSensitivity.toFixed(2)
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 44
                    }
                }

                Text {
                    font.family: Theme.fontFamily
                    text: "Zoom performance"
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                OptionCheckBox {
                    text: "Coalesce wheel events"
                    checked: root.zoomCoalesceWheel
                    onToggled: {
                        root.zoomCoalesceWheel = checked;
                        root.save("board.zoomCoalesceWheel", checked);
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.separator
            }

            // --- Appearance ---
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    font.family: Theme.fontFamily
                    text: qsTr("Grid appearance")
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                BackgroundColorEditor {
                    Layout.fillWidth: true
                    board: root.board
                    settings: backendManager
                }

                // Minor lines
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        font.family: Theme.fontFamily
                        text: "Minor lines"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    Rectangle {
                        radius: Theme.cornerRadius
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        color: root.minorHex
                        opacity: clamp(root.minorAlpha, 0, 1)
                        border.width: 1
                        border.color: Theme.outline
                    }

                    Text {
                        font.family: Theme.fontFamily
                        text: root.minorHex
                        color: Theme.muted
                        font.pixelSize: Theme.fontCaption
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    ActionButton {
                        Layout.preferredWidth: 60
                        compact: true
                        text: qsTr("Pick")
                        onClicked: {
                            minorDialog.color = Qt.rgba(root.minorRgb.r, root.minorRgb.g, root.minorRgb.b, root.minorAlpha);
                            minorDialog.open();
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        font.family: Theme.fontFamily
                        text: "Minor alpha"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    ValueSlider {
                        Accessible.name: qsTr("Minor grid line opacity")
                        id: minorAlphaSlider
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: clamp(root.minorAlpha, 0, 1)

                        onMoved: root.minorAlpha = Math.round(value * 100) / 100

                        onPressedChanged: {
                            if (!pressed) {
                                root.minorAlpha = Math.round(value * 100) / 100;
                                root.save("board.gridMinorAlpha", root.minorAlpha);
                            }
                        }
                    }

                    Text {
                        font.family: Theme.fontFamily
                        text: root.minorAlpha.toFixed(2)
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 44
                    }
                }

                // Major lines
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        font.family: Theme.fontFamily
                        text: "Major lines"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    Rectangle {
                        radius: Theme.cornerRadius
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        color: root.majorHex
                        opacity: clamp(root.majorAlpha, 0, 1)
                        border.width: 1
                        border.color: Theme.outline
                    }

                    Text {
                        font.family: Theme.fontFamily
                        text: root.majorHex
                        color: Theme.muted
                        font.pixelSize: Theme.fontCaption
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    ActionButton {
                        Layout.preferredWidth: 60
                        compact: true
                        text: qsTr("Pick")
                        onClicked: {
                            majorDialog.color = Qt.rgba(root.majorRgb.r, root.majorRgb.g, root.majorRgb.b, root.majorAlpha);
                            majorDialog.open();
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        font.family: Theme.fontFamily
                        text: "Major alpha"
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 90
                    }

                    ValueSlider {
                        Accessible.name: qsTr("Major grid line opacity")
                        id: majorAlphaSlider
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: clamp(root.majorAlpha, 0, 1)

                        onMoved: root.majorAlpha = Math.round(value * 100) / 100

                        onPressedChanged: {
                            if (!pressed) {
                                root.majorAlpha = Math.round(value * 100) / 100;
                                root.save("board.gridMajorAlpha", root.majorAlpha);
                            }
                        }
                    }

                    Text {
                        font.family: Theme.fontFamily
                        text: root.majorAlpha.toFixed(2)
                        color: Theme.secondary
                        font.pixelSize: Theme.fontCaption
                        Layout.preferredWidth: 44
                    }
                }

                Text {
                    font.family: Theme.fontFamily
                    text: "Note: shader also fades lines based on grid density, so low alpha may make lines disappear sooner."
                    color: Theme.muted
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }
}
