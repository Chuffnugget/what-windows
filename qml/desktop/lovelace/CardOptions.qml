pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant" as Home
import "Editor.js" as Editor
import "CardOptionFields.js" as Options

// One editor at a time, even for a view with hundreds of nested cards.
ColumnLayout {
    id: panel
    objectName: "lovelaceOptions"
    required property var document
    required property var skip
    required property string cardType
    signal edited(var updated)
    property var path: []
    property string key: ""
    property bool adding: false
    property string draft: ""
    property bool confirmRemoval: false
    property string selectedType: "string"
    readonly property var branch: Editor.itemAt(document, path) || ({})
    readonly property bool array: branch instanceof Array
    readonly property var keys: array ? Array.from(branch, (_, i) => String(i))
        : Object.keys(branch).filter(k => Options.safeKey(k) && (path.length || !skip.includes(k))).sort()
    readonly property var item: key && Options.own(branch, key) ? branch[key] : undefined
    readonly property string kind: Options.kind(item)
    readonly property bool container: kind === "object" || kind === "list"
    readonly property bool invalid: !adding && !!key && kind === "number"
        && (!draft.trim() || !Number.isFinite(Number(draft))
            || (cardType !== "what-history" && Math.abs(Number(draft)) > Number.MAX_SAFE_INTEGER))
    readonly property var hints: array ? ({}) : Options.suggestions(branch, path, cardType)
    readonly property var choices: Object.keys(hints).filter(k => path.length || !skip.includes(k)).sort()
    readonly property var types: ["string", "number", "boolean", "object", "list", "null"]
    readonly property var initial: ["", 0, true, {}, [], null]
    spacing: Theme.spaceS

    function select(name) {
        key = name;
        confirmRemoval = false;
        adding = !key;
        draft = container || item === null || item === undefined ? "" : String(item);
        custom.clear();
        known.currentIndex = 0;
        selectedType = array && !["states", "stat_types", "entity_ids", "auto_play", "auto_pause",
                                  "lazy_unload", "hvac_modes", "stop_all_entities"].includes(path[path.length - 1])
            ? "object" : "string";
    }
    Component.onCompleted: select(keys[0] || "")
    function write(name, value, remove) {
        if (!Options.safeKey(name) || (!path.length && skip.includes(name))) return false;
        const copy = Editor.copyBranch(document, path);
        if (!copy) return false;
        const parent = copy.parent;
        if (array) {
            const index = Number(name);
            if (!Number.isInteger(index) || index < 0 || index > parent.length) return false;
            if (remove) parent.splice(index, 1);
            else parent[index] = value;
        } else if (remove) delete parent[name];
        else parent[name] = value;
        edited(copy.next);
        return true;
    }
    function commit() {
        if (invalid) return false;
        if (adding || !key || (kind !== "number" && kind !== "string")) return true;
        const value = kind === "number" ? Number(draft) : draft;
        return value === item || write(key, value, false);
    }
    function enter() {
        if (!container) return;
        path = path.concat([array ? Number(key) : key]);
        select(keys[0] || "");
    }
    function back() {
        if (!commit() || !path.length) return;
        const last = path[path.length - 1];
        path = path.slice(0, -1);
        select(String(last));
    }
    function add() {
        const name = array ? String(branch.length) : custom.text.trim();
        if (!Options.safeKey(name) || Options.own(branch, name)) return;
        if (write(name, initial[types.indexOf(selectedType)], false)) select(name);
    }
    function move(direction) {
        const index = Number(key), dest = index + direction;
        if (!array || dest < 0 || dest >= branch.length || !commit()) return;
        const copy = Editor.copyBranch(document, path);
        if (!copy) return;
        const list = copy.parent;
        list.splice(dest, 0, list.splice(index, 1)[0]);
        edited(copy.next);
        select(String(dest));
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.outline }
    RowLayout {
        Layout.fillWidth: true
        QuietButton {
            text: qsTr("Back")
            visible: panel.path.length > 0
            enabled: !panel.invalid
            onClicked: panel.back()
        }
        Home.PanelLabel {
            Layout.fillWidth: true
            font.weight: Font.DemiBold
            color: Theme.ink
            maximumLineCount: 1
            elide: Text.ElideLeft
            text: panel.path.length ? panel.path.map(k => typeof k === "number" ? k + 1 : k).join("  /  ")
                : panel.document?.views ? qsTr("Dashboard options") : qsTr("Card options")
        }
        QuietButton {
            text: panel.adding ? qsTr("Configured") : panel.array ? qsTr("+ Item") : qsTr("+ Option")
            enabled: !panel.invalid && (!panel.adding || panel.keys.length > 0)
            onClicked: if (panel.commit()) panel.select(panel.adding ? panel.keys[0] : "")
        }
    }
    RowLayout {
        visible: !panel.adding
        Layout.fillWidth: true
        ChoiceBox {
            objectName: "lovelaceOptionKey"
            Layout.fillWidth: true
            Layout.minimumWidth: 60
            Accessible.name: qsTr("Configured options")
            enabled: !panel.invalid
            model: panel.array ? panel.keys.map(k => {
                const v = panel.branch[k];
                return (Number(k) + 1) + "  ·  " + String(v?.name || v?.title || v?.entity || v?.type
                    || (typeof v === "object" ? Options.kind(v) : v)).slice(0, 90);
            }) : panel.keys
            currentIndex: panel.keys.indexOf(panel.key)
            onActivated: index => {
                const selected = panel.keys[index];
                if (panel.commit()) panel.select(selected);
            }
        }
        QuietButton {
            visible: panel.array
            text: qsTr("Up")
            enabled: !panel.invalid && Number(panel.key) > 0
            onClicked: panel.move(-1)
        }
        QuietButton {
            visible: panel.array
            text: qsTr("Down")
            enabled: !panel.invalid && Number(panel.key) < panel.keys.length - 1
            onClicked: panel.move(1)
        }
        QuietButton {
            text: panel.confirmRemoval ? qsTr("Confirm") : qsTr("Remove")
            onClicked: {
                if (!panel.confirmRemoval) panel.confirmRemoval = true;
                else if (panel.write(panel.key, null, true)) panel.select(panel.keys[0] || "");
            }
        }
    }
    ColumnLayout {
        visible: panel.adding
        Layout.fillWidth: true
        ChoiceBox {
            id: known
            objectName: "lovelaceSuggestedOption"
            Layout.fillWidth: true
            visible: !panel.array && panel.choices.length > 0
            Accessible.name: qsTr("Suggested options")
            model: [qsTr("Custom key")].concat(panel.choices)
            onActivated: index => {
                custom.text = index ? panel.choices[index - 1] : "";
                panel.selectedType = panel.hints[custom.text] || "string";
            }
        }
        InputField {
            id: custom
            objectName: "lovelaceCustomKey"
            visible: !panel.array
            Layout.fillWidth: true
            Accessible.name: qsTr("Option key")
            placeholderText: qsTr("Enter a YAML key")
            onTextEdited: {
                known.currentIndex = panel.choices.indexOf(text) + 1;
                if (panel.hints[text]) panel.selectedType = panel.hints[text];
            }
        }
        RowLayout {
            Layout.fillWidth: true
            ChoiceBox {
                Layout.fillWidth: true
                Accessible.name: qsTr("New value type")
                model: [qsTr("Text"), qsTr("Number"), qsTr("On or off"), qsTr("Group"), qsTr("List"), qsTr("Null")]
                currentIndex: panel.types.indexOf(panel.selectedType)
                onActivated: index => panel.selectedType = panel.types[index]
            }
            ActionButton {
                text: panel.array ? qsTr("Add item") : qsTr("Add option")
                enabled: panel.array || (Options.safeKey(custom.text.trim()) && !Options.own(panel.branch, custom.text.trim())
                    && (panel.path.length > 0 || !panel.skip.includes(custom.text.trim())))
                onClicked: panel.add()
            }
        }
    }
    ActionButton {
        objectName: "lovelaceOpenGroup"
        Layout.fillWidth: true
        visible: !panel.adding && panel.container
        text: panel.kind === "list" ? qsTr("Open list  ·  %1 items").arg(panel.item?.length || 0)
            : qsTr("Open group  ·  %1 options").arg(panel.container ? Object.keys(panel.item).length : 0)
        onClicked: panel.enter()
    }
    OptionCheckBox {
        visible: !panel.adding && panel.kind === "boolean"
        text: checked ? qsTr("Enabled") : qsTr("Disabled")
        checked: panel.item === true
        onToggled: panel.write(panel.key, checked, false)
    }
    InputField {
        Layout.fillWidth: true
        objectName: "lovelaceOptionNumber"
        Accessible.name: panel.key
        visible: !panel.adding && panel.kind === "number"
        text: panel.draft
        onTextEdited: panel.draft = text
        onEditingFinished: panel.commit()
    }
    TextArea {
        Layout.fillWidth: true
        objectName: "lovelaceOptionText"
        Accessible.name: panel.key
        visible: !panel.adding && panel.kind === "string"
        text: panel.draft
        textFormat: TextEdit.PlainText
        selectByMouse: true
        wrapMode: TextEdit.WrapAnywhere
        font.pixelSize: Theme.fontBody
        color: Theme.ink
        padding: Theme.spaceM
        background: Rectangle { color: Theme.field; border.color: parent.activeFocus ? Theme.accent : Theme.outline; radius: Theme.cornerRadius }
        onTextChanged: if (activeFocus && visible) panel.draft = text
        onActiveFocusChanged: if (!activeFocus && visible) panel.commit()
    }
    Home.PanelLabel {
        Layout.fillWidth: true
        visible: panel.invalid || (!panel.adding && panel.kind === "null")
        color: panel.invalid ? Theme.error : Theme.secondary
        text: panel.invalid ? (panel.cardType === "what-history" ? qsTr("Enter a finite number before continuing.")
            : qsTr("Enter a number between −9007199254740991 and 9007199254740991.")) : qsTr("Empty value (null)")
    }
    Home.PanelLabel {
        Layout.fillWidth: true
        text: panel.cardType === "what-history" ? qsTr("These options are also available in settings.graph in the widget YAML.")
            : qsTr("WHAT saves all options in YAML. The preview shows native support. Browser scripts and CSS stay in YAML.")
    }
}
