import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../controls"
import "Bindings.js" as Bindings
import "../../TemplateFields.js" as Templates

ColumnLayout {
    id: editor
    objectName: "desktopEntityInspector"
    property var board: null
    property var widget: null
    property string picking: ""
    readonly property var definition: board && widget ? board.definition(widget.kind) : ({})
    readonly property var settings: widget && widget.settings ? widget.settings : ({})
    readonly property var displayBinding: settings.display || ({})
    readonly property var actionBinding: settings.action || ({})
    readonly property string widgetId: widget ? widget.idKey : ""
    readonly property var bridge: backendManager.homeAssistant
    property var candidate: null
    property var candidateInstall: null
    readonly property var actionRow: candidate || actionFeed.row
    readonly property var actions: Bindings.actionsFor(definition, actionRow)
    readonly property bool actionChanged: !candidate && !!Bindings.revisedAction(actionRow, actionBinding, Templates.expression, definition)
    readonly property var descriptor: !actionChanged && actions.find(item => Bindings.matchesAction(item, actionBinding)) || ({})
    onWidgetIdChanged: {
        picking = ""; candidate = null; candidateInstall = null;
        Qt.callLater(pickerRequested, widgetId);
    }
    signal pickerRequested(targetId: string)
    onPickerRequested: targetId => {
        if (targetId && targetId === widgetId && !displayBinding.entityId && !actionBinding.entityId)
            picking = definition.control ? "action" : "display";
    }
    function patch(key, value) {
        if (!board || !widgetId || board.exiting || board.selectedWidgetId !== widgetId) return;
        const change = {}; change[key] = value;
        board.patchWidgetSettings(widgetId, change);
    }
    function selectAction(descriptor) {
        const target = candidate ? Bindings.saved(candidateInstall, candidate) : actionBinding;
        if (!target.installationId || !descriptor) return;
        const next = Object.assign({}, target, {service: descriptor.id, variant: Bindings.variant(descriptor), data: {}, reviewRequired: false});
        if (!candidate && (!actionFeed.online || !actionFeed.row.entity_id)) return;
        if (actionChanged && !target.reviewRequired && descriptor.id === target.service)
            next.data = Bindings.actionDefaults(descriptor, target, Templates.expression);
        const field = Bindings.actionField(definition.filter, descriptor);
        next.field = field ? field.name : "";
        patch("action", next);
        candidate = null; candidateInstall = null; picking = "";
    }
    EntitySubscription {
        id: actionFeed
        bridge: editor.bridge
        binding: editor.actionBinding
        watching: editor.visible
    }
    EntitySubscription {
        id: displayFeed
        bridge: editor.bridge
        binding: editor.displayBinding
        watching: editor.visible
    }
    PanelLabel { Layout.fillWidth: true; color: Theme.ink; text: qsTr("Displayed entity") }
    PanelLabel {
        Layout.fillWidth: true
        text: editor.displayBinding.entityId ? [Bindings.homeLabel(editor.bridge, editor.displayBinding), editor.displayBinding.entityId].filter(Boolean).join(" · ") : qsTr("Choose which state to show on this widget.")
    }
    RowLayout {
        QuietButton { text: qsTr("Choose entity"); onClicked: { editor.candidate = null; editor.picking = editor.picking === "display" ? "" : "display"; } }
        QuietButton { visible: !!editor.displayBinding.entityId; text: qsTr("Clear"); onClicked: editor.patch("display", {}) }
    }
    ChoiceBox {
        readonly property var keys: ["", ...Object.keys(displayFeed.row.attributes || {}).filter(key => {
            const value = displayFeed.row.attributes[key]; return value !== null && typeof value !== "object";
        })]
        visible: !!editor.displayBinding.entityId && keys.length > 1 && !["HaGraph","HaCamera","HaCalendar","HaWeather"].includes(editor.definition.kind)
        Layout.fillWidth: true
        model: keys.map(key => key || qsTr("Entity state"))
        currentIndex: keys.indexOf(editor.displayBinding.attribute || "")
        Accessible.name: qsTr("Displayed state or attribute")
        onActivated: index => editor.patch("display", Object.assign({}, editor.displayBinding, {attribute: keys[index]}))
    }
    RowLayout {
        visible: editor.definition.kind === "HaGauge"
        Layout.fillWidth: true
        Repeater {
            model: ["gaugeMin", "gaugeMax"]
            delegate: InputField {
                required property string modelData
                Layout.fillWidth: true
                placeholderText: modelData === "gaugeMin" ? qsTr("Minimum") : qsTr("Maximum")
                Accessible.name: placeholderText
                text: editor.settings[modelData] === undefined || editor.settings[modelData] === null ? "" : String(editor.settings[modelData])
                validator: DoubleValidator { notation: DoubleValidator.StandardNotation; locale: "C" }
                onEditingFinished: if (!text.trim()) editor.patch(modelData, null); else if (acceptableInput) editor.patch(modelData, Number(text))
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        active: editor.definition.kind === "HaGraph"
        visible: active
        sourceComponent: GraphInspector {
            widgetId: editor.widgetId
            settings: editor.settings
            bridge: editor.bridge
            onChanged: graph => editor.patch("graph", graph)
        }
    }
    PanelLabel { visible: !!editor.definition.control; Layout.fillWidth: true; color: Theme.ink; text: qsTr("Action target") }
    PanelLabel {
        visible: !!editor.definition.control
        Layout.fillWidth: true
        color: editor.actionBinding.reviewRequired ? Theme.warning : Theme.secondary
        text: editor.actionBinding.reviewRequired ? qsTr("Select the action again to enable this imported control.")
              : editor.actionChanged ? qsTr("Action inputs changed. Choose the action again to update its saved inputs.")
              : editor.actionBinding.entityId ? [Bindings.homeLabel(editor.bridge, editor.actionBinding), editor.actionBinding.entityId, editor.actionBinding.service].filter(Boolean).join(" · ")
              : editor.displayBinding.entityId && !Bindings.actionsFor(editor.definition, displayFeed.row).length
                ? qsTr("Choose an entity to control with this widget.")
              : qsTr("Choose the entity and action to control.")
    }
    RowLayout {
        visible: !!editor.definition.control
        QuietButton { text: qsTr("Choose action target"); onClicked: { editor.candidate = null; editor.picking = editor.picking === "action" ? "" : "action"; } }
        QuietButton { text: qsTr("Clear"); visible: !!editor.actionBinding.entityId; onClicked: { editor.candidate = null; editor.patch("action", {}); } }
    }
    EntityBrowserDialog {
        visible: editor.visible && editor.picking !== ""
        bridge: editor.bridge
        heading: actionTargets ? qsTr("Choose an action target") : qsTr("Choose a displayed entity")
        actionTargets: editor.picking === "action"
        initialInstallation: (actionTargets ? editor.actionBinding.installationId || editor.displayBinding.installationId
                                            : editor.displayBinding.installationId || editor.actionBinding.installationId) || ""
        kind: actionTargets ? editor.definition.actionFilter || editor.definition.filter || "button"
                            : editor.definition.control ? "all" : editor.definition.filter || "all"
        onClosed: editor.picking = ""
        onBrowseReadingsRequested: editor.picking = "display"
        onChosen: (installation, row) => {
            if (editor.picking === "display") {
                editor.patch("display", Bindings.saved(installation, row));
                editor.picking = "";
            } else {
                editor.candidate = row;
                editor.candidateInstall = installation;
                editor.picking = "";
                const options = Bindings.actionsFor(editor.definition, row);
                if (options.length === 1) editor.selectAction(options[0]);
            }
        }
    }
    PanelLabel {
        visible: !!editor.candidate
        Layout.fillWidth: true
        text: !editor.candidate ? "" : editor.actions.length ? qsTr("Choose an action for %1.").arg(editor.candidate.name || editor.candidate.entity_id)
                                   : qsTr("No compatible action is permitted for this entity.")
    }
    ChoiceBox {
        visible: !!editor.definition.control && editor.actions.length > 0
        Layout.fillWidth: true
        model: editor.actions
        textRole: "label"
        Accessible.name: qsTr("Home Assistant action")
        currentIndex: editor.candidate || editor.actionBinding.reviewRequired || editor.actionChanged ? -1 : editor.actions.findIndex(item => Bindings.matchesAction(item, editor.actionBinding))
        displayText: currentIndex < 0 ? qsTr("Choose an action") : currentText
        onActivated: index => editor.selectAction(editor.actions[index])
    }
    ChoiceBox {
        readonly property var choices: (editor.descriptor.fields || []).filter(field => {
            return !!Bindings.actionField(editor.definition.filter, {fields:[field]});
        })
        visible: !editor.candidate && choices.length > 1
        Layout.fillWidth: true
        model: choices
        textRole: "label"
        currentIndex: Math.max(0, choices.findIndex(field => field.name === editor.actionBinding.field))
        Accessible.name: qsTr("Controlled value")
        onActivated: index => editor.patch("action", Object.assign({}, editor.actionBinding, {field: choices[index].name, data:{}}))
    }
    ActionFields {
        service: editor.descriptor.id || ""
        templateBridge: editor.bridge
        templateHome: editor.actionBinding.installationId || ""
        visible: !editor.candidate && !!editor.descriptor.id && !editor.actionBinding.reviewRequired
        Layout.fillWidth: true
        contextKey: [editor.widgetId, editor.board?._activeProfileName, Bindings.key(editor.actionBinding), editor.actionBinding.service, editor.actionBinding.variant].join("/")
        fields: (editor.descriptor.fields || []).filter(field => !Bindings.secret(field) && field.name !== editor.actionBinding.field)
        values: editor.actionBinding.data || ({})
        onChanged: (name, value) => {
            const data = Bindings.actionData(editor.actionBinding.data);
            if (value === undefined) delete data[name]; else data[name] = value;
            editor.patch("action", Object.assign({}, editor.actionBinding, {data: data}));
        }
    }
}
