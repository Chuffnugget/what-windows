import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "controls"
import "widgets/homeassistant"
import "widgets/homeassistant/Bindings.js" as Bindings

ColumnLayout {
    id: editor
    objectName: "widgetYamlEditor"
    required property var board
    readonly property string targetKey: JSON.stringify([board._activeProfileName, board.selectedWidgetId])
    property string loadedKey: ""
    property string original: ""
    property string errorMessage: ""
    readonly property bool dirty: field.text !== original
    property bool showLive: false
    readonly property var settings: board.selectedWidget?.settings || ({})
    readonly property var definition: board.definition(board.selectedWidget?.kind || "")
    readonly property var displayBinding: settings.display || ({})
    readonly property var actionBinding: definition.control && definition.kind !== "HaEntity"
        && (definition.kind !== "HaLight" || Bindings.legacyLight(settings)) ? settings.action || ({}) : ({})
    readonly property bool hasBinding: !!definition.filter && !!(displayBinding.entityId || actionBinding.entityId)
    spacing: Theme.spaceS

    function loadDraft(discard) {
        if (!board.selectedWidget) return;
        loadedKey = "";
        if (discard) board.widgetYamlDrafts.delete(targetKey);
        const saved = board.widgetYamlDrafts.get(targetKey);
        original = saved ? saved.original : board.selectedWidgetYaml();
        field.text = saved ? saved.text : original;
        field.cursorPosition = 0;
        errorMessage = "";
        loadedKey = targetKey;
    }
    function applyDraft() {
        if (loadedKey !== targetKey) return false;
        if (!dirty) return true;
        errorMessage = board.applyWidgetYaml(board._activeProfileName, board.selectedWidgetId, original, field.text);
        if (errorMessage) return false;
        loadDraft(true);
        return true;
    }
    onTargetKeyChanged: { showLive = false; Qt.callLater(loadDraft, false); }
    Component.onCompleted: loadDraft(false)
    Connections {
        target: editor.board
        function onLayoutRevisionChanged() {
            if (editor.loadedKey === editor.targetKey && !editor.dirty && editor.visible
                    && editor.original !== editor.board.selectedWidgetYaml())
                editor.loadDraft(false);
        }
    }
    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        TextArea {
            id: field
            objectName: "widgetYamlText"
            Accessible.name: qsTr("Widget YAML")
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.WrapAnywhere
            selectByMouse: true
            font.family: "Consolas"
            font.pixelSize: Theme.fontBody
            color: Theme.ink
            selectionColor: Theme.selected
            padding: Theme.spaceS
            background: Rectangle {
                color: Theme.field
                radius: Theme.cornerRadius
                border.color: field.activeFocus ? Theme.accent : Theme.outline
            }
            onTextChanged: {
                if (!editor.loadedKey) return;
                if (text !== editor.original) editor.board.widgetYamlDrafts.set(editor.loadedKey, {original: editor.original, text: text});
                else editor.board.widgetYamlDrafts.delete(editor.loadedKey);
                editor.errorMessage = "";
            }
        }
    }
    QuietButton {
        visible: editor.hasBinding
        text: editor.showLive ? qsTr("Hide live entity data") : qsTr("Show live entity data")
        onClicked: editor.showLive = !editor.showLive
    }
    Loader {
        Layout.fillWidth: true
        Layout.preferredHeight: active ? 150 : 0
        visible: active
        active: editor.visible && editor.hasBinding && editor.showLive
        sourceComponent: ScrollView {
            id: live
            clip: true
            function snapshot(feed) {
                const result = {installation: feed.installation.displayName || feed.binding.installationName || feed.binding.installationId,
                                entity_id: feed.binding.entityId};
                if (!feed.online) result.status = qsTr("Home Assistant disconnected or sharing unavailable");
                else if (feed.limitReached) result.status = qsTr("Subscription limit reached");
                else if (!Object.keys(feed.row).length) result.status = qsTr("Waiting for entity data");
                else result.reported = feed.row;
                return result;
            }
            property EntitySubscription displayFeed: EntitySubscription {
                id: displayed
                bridge: backendManager.homeAssistant
                binding: editor.displayBinding
                watching: !!binding.entityId
            }
            property EntitySubscription actionFeed: EntitySubscription {
                id: action
                bridge: backendManager.homeAssistant
                binding: editor.actionBinding
                watching: !!binding.entityId && identity !== displayed.identity
            }
            TextArea {
                objectName: "widgetLiveEntityData"
                Accessible.name: qsTr("Live Home Assistant entity data")
                readOnly: true
                selectByMouse: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.WrapAnywhere
                font.family: "Consolas"
                font.pixelSize: Theme.fontCaption
                color: Theme.secondary
                text: {
                    const data = {};
                    if (displayed.watching) data.display = live.snapshot(displayed);
                    if (action.watching) data.action = live.snapshot(action);
                    return backendManager.entityDataYaml(data);
                }
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: editor.errorMessage.length > 0
        text: editor.errorMessage
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Theme.error
    }
    RowLayout {
        Layout.fillWidth: true
        QuietButton {
            text: qsTr("Discard edits")
            enabled: editor.dirty
            onClicked: editor.loadDraft(true)
        }
        Item { Layout.fillWidth: true }
        ActionButton {
            objectName: "applyWidgetYaml"
            text: qsTr("Apply YAML")
            primary: true
            enabled: editor.dirty
            onClicked: editor.applyDraft()
        }
    }
}
