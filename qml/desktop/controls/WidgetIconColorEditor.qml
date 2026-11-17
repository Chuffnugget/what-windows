import QtQuick
import QtQuick.Layouts
import Qt.labs.platform as Platform

ColumnLayout {
    id: root
    objectName: "widgetIconColorEditor"
    required property var board
    readonly property var widget: board.selectedWidget
    readonly property string targetId: widget ? widget.idKey : ""
    readonly property string profileName: board._activeProfileName
    readonly property color displayColor: Theme.widgetIconColor(widget ? widget.settings : null)
    readonly property bool usesAccent: !widget || !widget.settings || !/^#[0-9a-f]{6}$/i.test(String(widget.settings.iconColor || ""))
    property bool invalidInput: false
    property string dialogTarget: ""
    property string dialogProfile: ""
    enabled: !!widget && !board.exiting
    spacing: 8

    function saveColor(value, target, profile) {
        if (!target || board.selectedWidgetId !== target || board._activeProfileName !== profile || !board.selectedWidget || board.exiting)
            return;
        const hex = value.trim().toLowerCase();
        invalidInput = hex.length > 0 && !/^#[0-9a-f]{6}$/.test(hex);
        if (!invalidInput) {
            board.patchWidgetSettings(target, {iconColor: hex});
            colorInput.text = Qt.binding(() => root.displayColor.toString());
        }
    }
    function cancelEdit() {
        invalidInput = false;
        if (colorDialog) colorDialog.close();
        if (colorInput) {
            colorInput.edited = false;
            colorInput.text = Qt.binding(() => root.displayColor.toString());
        }
    }
    onTargetIdChanged: cancelEdit()
    onProfileNameChanged: cancelEdit()
    Connections {
        target: root.board
        function onExitingChanged() { if (root.board.exiting) root.cancelEdit(); }
    }

    RowLayout {
        Layout.fillWidth: true
        Text {
            font.family: Theme.fontFamily
            Layout.fillWidth: true
            text: qsTr("Icon colour")
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
        }
        Rectangle {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            radius: Theme.cornerRadius
            color: root.displayColor
            border.color: Theme.outline
        }
        ActionButton {
            objectName: "pickWidgetIconColor"
            compact: true
            text: qsTr("Pick")
            onClicked: {
                root.dialogTarget = root.targetId;
                root.dialogProfile = root.profileName;
                colorDialog.color = root.displayColor;
                colorDialog.open();
            }
        }
    }
    InspectorField {
        id: colorInput
        objectName: "widgetIconColorInput"
        property bool edited: false
        targetId: root.targetId
        profileName: root.profileName
        Layout.fillWidth: true
        text: root.displayColor.toString()
        maximumLength: 7
        Accessible.name: qsTr("Widget icon colour hex value")
        onTextEdited: edited = true
        onEditingFinished: {
            if (edited && canCommit(root.board))
                root.saveColor(text, editingTarget, editingProfile);
            edited = false;
        }
    }
    Text {
        font.family: Theme.fontFamily
        Layout.fillWidth: true
        visible: root.invalidInput || root.usesAccent
        text: root.invalidInput ? qsTr("Enter a colour such as #1EB9E8.") : qsTr("Using app accent")
        color: root.invalidInput ? Theme.error : Theme.muted
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.WordWrap
    }
    ActionButton {
        objectName: "resetWidgetIconColor"
        text: qsTr("Use app accent")
        onClicked: root.saveColor("", root.targetId, root.profileName)
    }
    Platform.ColorDialog {
        id: colorDialog
        objectName: "widgetIconColorDialog"
        title: qsTr("Widget icon colour")
        onAccepted: root.saveColor(color.toString(), root.dialogTarget, root.dialogProfile)
    }
}
