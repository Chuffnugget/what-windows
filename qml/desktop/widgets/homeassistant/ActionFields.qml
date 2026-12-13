import QtQuick
import QtQuick.Layouts
import "../../controls"
import "../.." as Desktop
import "../../TemplateFields.js" as Templates
import "Bindings.js" as Bindings

ColumnLayout {
    id: form
    property bool live: false
    property string service: ""
    property var templateBridge: null
    property string templateHome: ""
    property string contextKey: ""
    property var fields: []
    property var values: ({})
    readonly property int remainingTemplates: (templateBridge?.maximumActionTemplates || 0)
        - Object.values(values || {}).filter(Templates.expression).length
    signal changed(string name, var value)
    function conflictWith(name, value) {
        if (live || value === undefined || !["light.turn_on", "climate.set_temperature_range"].includes(service)) return "";
        return Bindings.actionConflict(service, Object.assign({}, values, {[name]: value}));
    }
    // Template results can change between preview and execution. Warn here
    // but only block saves for a conflict known from the saved arguments.
    readonly property string previewConflict: {
        if (live || !["light.turn_on", "climate.set_temperature_range"].includes(service)) return "";
        const data = Object.assign({}, values);
        for (let i = 0; i < fieldList.count; ++i) {
            const row = fieldList.itemAt(i);
            if (row?.templateMode && row.previewValue !== undefined) data[row.spec.name] = row.previewValue;
        }
        return Bindings.actionConflict(service, data);
    }
    spacing: 4
    PanelLabel {
        objectName: "desktopActionTemplateBudget"
        Layout.fillWidth: true
        visible: !!form.templateBridge && !form.live && form.fields.length > 0
        text: form.remainingTemplates < 0
            ? qsTr("Too many action templates. Replace %1 with literal values.").arg(-form.remainingTemplates)
            : qsTr("Action templates remaining · %1 of %2").arg(form.remainingTemplates).arg(form.templateBridge?.maximumActionTemplates || 0)
        color: form.remainingTemplates < 0 ? Theme.warning : Theme.secondary
    }
    Repeater {
        id: fieldList
        model: form.fields
        delegate: ColumnLayout {
            id: fieldRow
            required property var modelData
            readonly property var spec: modelData
            readonly property var current: Bindings.actionValue(form.values, spec.name)
            property bool composing: false
            readonly property bool supportsTemplate: !!form.templateBridge && !form.live && !Bindings.secret(spec)
            readonly property bool canUseTemplate: form.remainingTemplates > 0 || Templates.expression(current)
            readonly property bool templateMode: supportsTemplate && (composing || Templates.expression(current))
            readonly property var previewValue: templateMode ? fieldEditor.item?.resolvedValue : undefined
            Layout.fillWidth: true
            spacing: 3
            RowLayout {
                Layout.fillWidth: true
                PanelLabel {
                    Layout.fillWidth: true
                    text: (fieldRow.spec.label || fieldRow.spec.name) + (fieldRow.spec.required ? "" : qsTr(" (optional)"))
                }
                ActionButton {
                    objectName: "desktopActionTemplate-" + fieldRow.spec.name
                    visible: fieldRow.supportsTemplate
                    enabled: fieldRow.templateMode || fieldRow.canUseTemplate
                    text: fieldRow.templateMode ? qsTr("Use value") : qsTr("Template")
                    onClicked: {
                        if (fieldRow.templateMode) {
                            fieldRow.composing = false;
                            if (Templates.expression(fieldRow.current)) form.changed(fieldRow.spec.name, undefined);
                        } else fieldRow.composing = true;
                    }
                }
            }
            Loader {
                id: fieldEditor
                Layout.fillWidth: true
                sourceComponent: fieldRow.templateMode ? templateInput
                    : fieldRow.spec.type === "select" || fieldRow.spec.type === "boolean" ? choice : input
            }
            Component {
                id: templateInput
                ColumnLayout {
                    id: templateEditor
                    readonly property var resolvedValue: Bindings.actionResult(fieldRow.spec, preview.value)
                    readonly property string conflict: Templates.expression(expression.text)
                        ? form.conflictWith(fieldRow.spec.name, expression.text) : ""
                    InputField {
                        id: expression
                        Layout.fillWidth: true
                        maximumLength: 1024
                        text: Templates.expression(fieldRow.current) ? fieldRow.current : ""
                        placeholderText: "{{ states('sensor.level') | float(0) }}"
                        Accessible.name: qsTr("Action value template")
                        onTextEdited: delay.restart()
                    }
                    Timer { id: delay; interval: 300; onTriggered: preview.source = expression.text }
                    Desktop.WidgetTemplateValue {
                        id: preview
                        field: "action"
                        homeId: form.templateHome
                        bridge: form.templateBridge
                        enabledForWidget: expression.visible
                        Component.onCompleted: source = expression.text
                    }
                    PanelLabel {
                        Layout.fillWidth: true
                        visible: Templates.expression(expression.text)
                        text: templateEditor.conflict || preview.problem || (templateEditor.resolvedValue !== undefined
                            ? qsTr("Preview · %1").arg(String(preview.value))
                            : qsTr("The result is outside this action's allowed values."))
                    }
                    ActionButton {
                        text: qsTr("Save action template")
                        enabled: fieldRow.canUseTemplate && Templates.expression(expression.text) && !templateEditor.conflict
                        onClicked: form.changed(fieldRow.spec.name, expression.text)
                    }
                }
            }
            Component {
                id: choice
                ChoiceBox {
                    readonly property var opts: fieldRow.spec.type === "boolean" ? [false, true] : fieldRow.spec.options || []
                    model: [qsTr("Choose…"), ...opts.map(value => String(value))]
                    currentIndex: opts.indexOf(fieldRow.current) + 1
                    displayText: form.live && Templates.expression(fieldRow.current) ? qsTr("Saved template") : currentText
                    Accessible.name: fieldRow.spec.label || fieldRow.spec.name
                    onActivated: index => form.changed(fieldRow.spec.name, index ? opts[index - 1] : undefined)
                }
            }
            Component {
                id: input
                ColumnLayout {
                    spacing: 3
                    InputField {
                        id: field
                        Layout.fillWidth: true
                        objectName: "desktopActionInput-" + fieldRow.spec.name
                        Accessible.name: fieldRow.spec.label || fieldRow.spec.name
                        echoMode: Bindings.secret(fieldRow.spec) ? TextInput.Password : TextInput.Normal
                        // TextInput limits UTF-16 units. HA counts Unicode code points.
                        maximumLength: 4096
                        placeholderText: ({date:"YYYY-MM-DD", time:"HH:MM:SS", datetime:"YYYY-MM-DD HH:MM:SS", color:"#RRGGBB",
                            number:[fieldRow.spec.min,fieldRow.spec.max].filter(value => value !== undefined).join(" – ")})[fieldRow.spec.type] || ""
                        Binding {
                            target: field
                            property: "text"
                            when: !field.activeFocus && !field.editingDefault
                            restoreMode: Binding.RestoreNone
                            value: fieldRow.current === undefined ? "" : fieldRow.spec.type === "color" && fieldRow.current instanceof Array
                                   ? "#" + fieldRow.current.map(n => Number(n).toString(16).padStart(2,"0")).join("") : String(fieldRow.current)
                        }
                        property bool editingDefault: false
                        property string editingKey: form.contextKey
                        onActiveFocusChanged: if (activeFocus) editingKey = form.contextKey
                        // Only an explicit clear omits an optional argument. Keep malformed
                        // text in live drafts so validation can block dispatch until fixed.
                        function parseInput(text) {
                            if (!text.length) return undefined;
                            if (fieldRow.spec.type === "number" && text.trim() && Number.isFinite(Number(text)))
                                return Number(text);
                            if (fieldRow.spec.type === "color" && /^#[0-9a-f]{6}$/i.test(text))
                                return [1,3,5].map(i => parseInt(text.slice(i,i+2),16));
                            return text;
                        }
                        readonly property string conflict: editingDefault ? form.conflictWith(fieldRow.spec.name, parseInput(text)) : ""
                        readonly property bool invalidDraft: {
                            if (!form.live && !editingDefault) return false;
                            if (conflict) return true;
                            const value = parseInput(text);
                            return value !== undefined && !Templates.expression(value) && !Bindings.validActionValue(fieldRow.spec, value);
                        }
                        onTextEdited: {
                            if (form.live) form.changed(fieldRow.spec.name, parseInput(text));
                            else editingDefault = true;
                        }
                        onEditingFinished: {
                            if (!editingDefault || editingKey !== form.contextKey || invalidDraft) return;
                            const value = parseInput(text);
                            editingDefault = false;
                            if (fieldRow.supportsTemplate && Templates.expression(value) && !fieldRow.canUseTemplate) return;
                            form.changed(fieldRow.spec.name, value);
                        }
                    }
                    PanelLabel {
                        visible: field.invalidDraft
                        color: Theme.warning
                        text: field.conflict || (form.live ? qsTr("Check this value.") : qsTr("Invalid value. The saved setting is unchanged."))
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
    PanelLabel {
        objectName: "desktopActionPreviewConflict"
        Layout.fillWidth: true
        text: form.previewConflict
        visible: !!text
        color: Theme.warning
    }
}
