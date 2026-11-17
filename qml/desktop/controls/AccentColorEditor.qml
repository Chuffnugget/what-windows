import QtQuick
import QtQuick.Layouts
import Qt.labs.platform as Platform

ColumnLayout {
    id: root
    property var board: null
    property bool invalidInput: false
    readonly property color accent: backendManager.accentColor
    spacing: 8
    enabled: !board || !board.exiting
    function save(value) {
        invalidInput = !/^#[0-9a-f]{6}$/i.test(value);
        if (!invalidInput) {
            backendManager.saveSetting("ui.accent", value.toLowerCase());
            hexInput.text = Qt.binding(() => root.accent.toString());
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Text {
            font.family: Theme.fontFamily
            Layout.fillWidth: true
            text: qsTr("Accent colour")
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
        }
        Rectangle {
            Layout.preferredWidth: 28
            Layout.preferredHeight: 28
            radius: Theme.cornerRadius
            color: root.accent
            border.color: Theme.outline
        }
        ActionButton {
            compact: true
            text: qsTr("Pick")
            onClicked: {
                colorDialog.color = root.accent;
                colorDialog.open();
            }
        }
    }
    ChoiceBox {
        objectName: "accentPreset"
        Layout.fillWidth: true
        model: [
            {label: qsTr("WHAT blue · default"), value: "#1eb9e8"},
            {label: qsTr("Purple"), value: "#c6b2e8"},
            {label: qsTr("Green"), value: "#94d4af"},
            {label: qsTr("Orange"), value: "#e6b572"},
            {label: qsTr("Red"), value: "#ff8585"},
            {label: qsTr("Custom"), value: ""}
        ]
        textRole: "label"
        valueRole: "value"
        currentIndex: {
            const found = model.findIndex(option => option.value === root.accent.toString());
            return found >= 0 ? found : 5;
        }
        onActivated: if (currentValue.length) root.save(currentValue)
        Accessible.name: qsTr("Accent colour preset")
    }
    InputField {
        id: hexInput
        objectName: "accentHexInput"
        Layout.fillWidth: true
        text: root.accent.toString()
        maximumLength: 7
        Accessible.name: qsTr("Accent colour hex value")
        onEditingFinished: root.save(text.trim())
    }
    Text {
        font.family: Theme.fontFamily
        Layout.fillWidth: true
        visible: root.invalidInput
        text: qsTr("Enter a colour such as #1EB9E8.")
        color: Theme.error
        font.pixelSize: Theme.fontSmall
    }
    ActionButton {
        objectName: "resetAccentButton"
        text: qsTr("Set to default")
        onClicked: root.save("#1eb9e8")
    }
    Platform.ColorDialog {
        id: colorDialog
        title: qsTr("Accent colour")
        onAccepted: root.save(color.toString())
    }
}
