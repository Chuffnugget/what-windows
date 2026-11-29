import QtQuick
import QtQuick.Layouts
import "../../controls"
import "../.." as Desktop
import "../../TemplateFields.js" as Templates
import "Bindings.js" as Bindings

ColumnLayout {
    id: form
    property bool live: false
    property var templateBridge: null
    property string templateHome: ""
    property string contextKey: ""
    property var fields: []
    property var values: ({})
    signal changed(string name, var value)
    spacing: 4
    Repeater {
        model: form.fields
        delegate: ColumnLayout {
            id: fieldRow
            required property var modelData
            readonly property var spec: modelData
            readonly property var current: form.values[spec.name]
            property bool composing: false
            readonly property bool supportsTemplate: !!form.templateBridge && !form.live && !Bindings.secret(spec)
            readonly property bool templateMode: supportsTemplate && (composing || Templates.expression(current))
            Layout.fillWidth: true
            spacing: 3
            RowLayout {
                Layout.fillWidth: true
                PanelLabel {
                    Layout.fillWidth: true
                    text: (fieldRow.spec.label || fieldRow.spec.name) + (fieldRow.spec.required ? "" : qsTr(" (optional)"))
                }
                ActionButton {
                    visible: fieldRow.supportsTemplate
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
                Layout.fillWidth: true
                sourceComponent: fieldRow.templateMode ? templateInput
                    : fieldRow.spec.type === "select" || fieldRow.spec.type === "boolean" ? choice : input
            }
            Component {
                id: templateInput
                ColumnLayout {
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
                        text: preview.problem || (Templates.validActionResult(fieldRow.spec, preview.value)
                            ? qsTr("Preview · %1").arg(String(preview.value))
                            : qsTr("The result is outside this action's allowed values."))
                    }
                    ActionButton {
                        text: qsTr("Save action template")
                        enabled: Templates.expression(expression.text)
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
                    Accessible.name: fieldRow.spec.label || fieldRow.spec.name
                    onActivated: index => form.changed(fieldRow.spec.name, index ? opts[index - 1] : undefined)
                }
            }
            Component {
                id: input
                InputField {
                    id: field
                    Accessible.name: fieldRow.spec.label || fieldRow.spec.name
                    echoMode: Bindings.secret(fieldRow.spec) ? TextInput.Password : TextInput.Normal
                    maximumLength: Math.min(fieldRow.spec.max_length || 1024, 4096)
                    placeholderText: ({date:"YYYY-MM-DD", time:"HH:MM:SS", datetime:"YYYY-MM-DD HH:MM:SS", color:"#RRGGBB",
                        number:[fieldRow.spec.min,fieldRow.spec.max].filter(value => value !== undefined).join(" – ")})[fieldRow.spec.type] || ""
                    Binding {
                        target: field
                        property: "text"
                        when: !field.activeFocus
                        restoreMode: Binding.RestoreNone
                        value: fieldRow.current === undefined ? "" : fieldRow.spec.type === "color" && Array.isArray(fieldRow.current)
                               ? "#" + fieldRow.current.map(n => Number(n).toString(16).padStart(2,"0")).join("") : String(fieldRow.current)
                    }
                    onTextEdited: if (form.live) updateValue()
                    property string editingKey: form.contextKey
                    onActiveFocusChanged: if (activeFocus) editingKey = form.contextKey
                    onEditingFinished: if (!form.live && editingKey === form.contextKey) updateValue()
                    function updateValue() {
                        if (!text.length) { form.changed(fieldRow.spec.name, undefined); return; }
                        let value = text;
                        if (fieldRow.spec.type === "number") {
                            value = Number(text);
                            if (!Number.isFinite(value) || value < (fieldRow.spec.min ?? -Infinity) || value > (fieldRow.spec.max ?? Infinity)) { form.changed(fieldRow.spec.name, undefined); return; }
                        } else if (fieldRow.spec.type === "color") {
                            if (!/^#[0-9a-f]{6}$/i.test(text)) { form.changed(fieldRow.spec.name, undefined); return; }
                            value = [1,3,5].map(i => parseInt(text.slice(i,i+2),16));
                        }
                        form.changed(fieldRow.spec.name, value);
                    }
                }
            }
        }
    }
}
