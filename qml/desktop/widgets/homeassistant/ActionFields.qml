import QtQuick
import QtQuick.Layouts
import "../../controls"
import "Bindings.js" as Bindings

ColumnLayout {
    id: form
    property bool live: false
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
            Layout.fillWidth: true
            spacing: 3
            PanelLabel {
                Layout.fillWidth: true
                text: (fieldRow.spec.label || fieldRow.spec.name) + (fieldRow.spec.required ? "" : qsTr(" (optional)"))
            }
            Loader {
                Layout.fillWidth: true
                sourceComponent: fieldRow.spec.type === "select" || fieldRow.spec.type === "boolean" ? choice : input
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
