import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var board
    readonly property var widget: board.selectedWidget
    readonly property string targetId: widget ? widget.idKey : ""
    readonly property string profileName: board._activeProfileName
    readonly property string customIcon: widget && widget.settings && widget.settings.icon ? String(widget.settings.icon) : ""
    readonly property string displayIcon: customIcon || board.defaultWidgetIcon(widget ? widget.kind : "", widget ? widget.settings : null)
    readonly property color displayColor: Theme.widgetIconColor(widget ? widget.settings : null)
    property bool invalidInput: false
    property string pickerTarget: ""
    property string pickerProfile: ""
    spacing: 8
    function saveIcon(value, target, profile) {
        if (!target || target !== targetId || profile !== profileName || board.exiting)
            return;
        const canonical = value.trim().length ? backendManager.iconLibrary.canonicalId(value) : "";
        invalidInput = value.trim().length > 0 && !canonical.length;
        if (!invalidInput) {
            board.patchWidgetSettings(target, {icon: canonical});
            iconInput.text = Qt.binding(() => root.customIcon);
        }
    }
    function cancelPicker() {
        invalidInput = false;
        if (picker) picker.close();
        if (iconInput) iconInput.text = Qt.binding(() => root.customIcon);
    }
    onTargetIdChanged: cancelPicker()
    onProfileNameChanged: cancelPicker()
    Text {
        font.family: Theme.fontFamily
        text: qsTr("Icon")
        color: Theme.secondary
        font.pixelSize: Theme.fontCaption
    }
    RowLayout {
        Layout.fillWidth: true
        Glyph {
            objectName: "widgetIconPreview"
            name: root.displayIcon
            ink: root.displayColor
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
        }
        InspectorField {
            id: iconInput
            objectName: "widgetIconInput"
            enabled: backendManager.iconLibrary.ready
            targetId: root.targetId
            profileName: root.profileName
            Layout.fillWidth: true
            text: root.customIcon
            placeholderText: root.displayIcon
            Accessible.name: qsTr("Widget icon ID")
            onEditingFinished: if (canCommit(root.board))
                root.saveIcon(text, editingTarget, root.profileName)
        }
    }
    Text {
        font.family: Theme.fontFamily
        Layout.fillWidth: true
        visible: root.invalidInput
        text: qsTr("Unknown or unavailable icon. Choose an icon from the library.")
        color: Theme.error
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.WordWrap
    }
    RowLayout {
        ActionButton {
            objectName: "browseWidgetIcons"
            text: qsTr("Browse icons")
            onClicked: {
                root.pickerTarget = root.targetId;
                root.pickerProfile = root.profileName;
                picker.open();
            }
        }
        ActionButton {
            objectName: "resetWidgetIcon"
            text: qsTr("Set to default")
            onClicked: root.saveIcon("", root.targetId, root.profileName)
        }
    }
    WidgetIconColorEditor {
        Layout.fillWidth: true
        board: root.board
    }
    IconPicker {
        id: picker
        library: backendManager.iconLibrary
        selectedId: root.displayIcon
        iconColor: root.displayColor
        onChosen: iconId => root.saveIcon(iconId, root.pickerTarget, root.pickerProfile)
    }
}
