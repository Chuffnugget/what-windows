import QtQuick
import QtQuick.Layouts
import Qt.labs.platform as Platform

ColumnLayout {
    id: root
    objectName: "backgroundColorEditor"
    required property var settings
    property string settingPrefix: "board.gridBg"
    property color defaultColor: Theme.defaultBoardBackground
    property string label: qsTr("Background")
    readonly property string hexKey: settingPrefix + "Hex"
    readonly property string alphaKey: settingPrefix + "Alpha"
    property var board: null
    property color backgroundRgb: settings.loadSetting(hexKey, Qt.rgba(defaultColor.r, defaultColor.g, defaultColor.b, 1).toString())
    property real backgroundAlpha: settings.loadSetting(alphaKey, defaultColor.a)
    readonly property color backgroundColor: Qt.rgba(backgroundRgb.r, backgroundRgb.g, backgroundRgb.b, Math.max(0, Math.min(1, backgroundAlpha)))
    readonly property string rgbaText: "rgba(" + Math.round(backgroundRgb.r * 255) + ", " + Math.round(backgroundRgb.g * 255) + ", " + Math.round(backgroundRgb.b * 255) + ", " + Math.round(backgroundColor.a * 1000) / 1000 + ")"
    property bool invalidInput: false
    enabled: !board || !board.exiting
    spacing: 8

    function saveColor(color) {
        if (!enabled)
            return;
        const hex = "#" + [color.r, color.g, color.b].map(channel => Math.round(channel * 255).toString(16).padStart(2, "0")).join("");
        settings.saveSetting(hexKey, hex);
        settings.saveSetting(alphaKey, color.a);
        invalidInput = false;
        rgbaInput.text = rgbaText;
    }

    function applyRgba() {
        const match = /^rgba\(\s*(\d{1,3})\s*,\s*(\d{1,3})\s*,\s*(\d{1,3})\s*,\s*(\d*\.?\d+)\s*\)$/i.exec(rgbaInput.text.trim());
        invalidInput = !match || Number(match[1]) > 255 || Number(match[2]) > 255 || Number(match[3]) > 255 || Number(match[4]) > 1;
        if (!invalidInput)
            saveColor(Qt.rgba(Number(match[1]) / 255, Number(match[2]) / 255, Number(match[3]) / 255, Number(match[4])));
    }

    onBackgroundColorChanged: if (rgbaInput && !rgbaInput.activeFocus && !invalidInput)
        rgbaInput.text = rgbaText

    Connections {
        target: root.settings
        function onSettingsChanged(key, value) {
            if (key === root.hexKey)
                root.backgroundRgb = String(value);
            else if (key === root.alphaKey)
                root.backgroundAlpha = Number(value);
        }
    }

    Platform.ColorDialog {
        id: colorDialog
        objectName: "backgroundColorDialog"
        title: root.label
        options: Platform.ColorDialog.ShowAlphaChannel
        onAccepted: root.saveColor(color)
    }

    RowLayout {
        Layout.fillWidth: true
        Text {
            font.family: Theme.fontFamily
            Layout.fillWidth: true
            text: qsTr("%1 · RGBA").arg(root.label)
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
        }
        Rectangle {
            radius: Theme.cornerRadius
            Layout.preferredWidth: 28
            Layout.preferredHeight: 28
            color: root.backgroundColor
            border.color: Theme.outline
        }
        ActionButton {
            compact: true
            text: qsTr("Pick")
            onClicked: {
                colorDialog.color = root.backgroundColor;
                colorDialog.open();
            }
        }
    }
    InputField {
        id: rgbaInput
        objectName: "backgroundRgbaInput"
        Layout.fillWidth: true
        text: root.rgbaText
        Accessible.name: qsTr("%1 RGBA colour").arg(root.label)
        onEditingFinished: root.applyRgba()
        Keys.onReturnPressed: root.applyRgba()
        Keys.onEnterPressed: root.applyRgba()
    }
    Text {
        font.family: Theme.fontFamily
        Layout.fillWidth: true
        visible: root.invalidInput
        text: qsTr("Use rgba(0–255, 0–255, 0–255, 0–1).")
        color: Theme.error
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.WordWrap
    }
    RowLayout {
        Layout.fillWidth: true
        Text {
            font.family: Theme.fontFamily
            text: qsTr("Opacity")
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
        }
        ValueSlider {
            objectName: "backgroundOpacitySlider"
            Layout.fillWidth: true
            Layout.minimumWidth: 60
            from: 0
            to: 1
            stepSize: 0.01
            value: root.backgroundColor.a
            Accessible.name: qsTr("%1 opacity").arg(root.label)
            onMoved: root.saveColor(Qt.rgba(root.backgroundRgb.r, root.backgroundRgb.g, root.backgroundRgb.b, value))
        }
        Text {
            font.family: Theme.fontFamily
            text: Math.round(root.backgroundColor.a * 100) + "%"
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
            Layout.preferredWidth: 36
        }
    }
    RowLayout {
        Layout.fillWidth: true
        ActionButton {
            text: qsTr("Apply")
            onClicked: root.applyRgba()
        }
        ActionButton {
            objectName: "backgroundDefaultButton"
            text: qsTr("Set to default")
            onClicked: root.saveColor(root.defaultColor)
        }
    }
}
