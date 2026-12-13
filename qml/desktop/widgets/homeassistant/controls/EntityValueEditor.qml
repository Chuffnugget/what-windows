import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation
import "../Bindings.js" as Bindings

ColumnLayout {
    id: editor
    required property var tile
    required property var action
    required property bool mayWrite
    readonly property string targetKey: JSON.stringify([tile?.actionContext || "", Presentation.key(action)])
    readonly property bool textValue: ["text.set_value", "input_text.set_value"].includes(action.id)
    // Keep an edit in progress when a new entity snapshot carries the same schema.
    readonly property string schema: JSON.stringify(Array.from(action.fields || []))
    readonly property var fields: JSON.parse(schema)
    readonly property var draft: tile?.inputDrafts?.[targetKey] || ({})
    readonly property var values: {
        const data = {}
        for (const field of fields) {
            if (Object.prototype.hasOwnProperty.call(draft, field.name)) {
                data[field.name] = draft[field.name]
            } else {
                const value = Presentation.fieldValue(tile?.displayRow || {}, field.name)
                if (value !== undefined && value !== null)
                    data[field.name] = field.type === "number" ? Number(value) : value
            }
        }
        return data
    }
    function validField(field) {
        const value = values[field.name]
        return value === undefined ? !field.required : Bindings.validActionValue(field, value, action.id)
    }
    spacing: Theme.spaceXs
    ActionFields {
        objectName: "desktopEntityInputFields"
        Layout.fillWidth: true
        fields: editor.fields
        values: editor.values
        contextKey: editor.targetKey
        live: true
        enabled: editor.mayWrite
        onChanged: (name, value) => {
            if (editor.mayWrite)
                editor.tile.editInput(editor.targetKey, editor.action, name, value === undefined && editor.textValue ? "" : value)
        }
    }
    QuietButton {
        objectName: "desktopApply-" + editor.action.id
        text: editor.action.label || qsTr("Apply")
        compact: true
        enabled: editor.mayWrite && Object.keys(editor.draft).length > 0 && editor.fields.every(field => editor.validField(field))
        onClicked: if (enabled) {
            if (editor.tile.runEntityAction(editor.action, editor.values, false) && editor.tile.pending)
                editor.tile.submittedInput = {key: editor.targetKey, draft: editor.draft}
        }
    }
}
