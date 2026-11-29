import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation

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
    property var draft: ({})
    property var submittedDraft: null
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
        if (value === undefined) return !field.required
        if (field.type === "number")
            return Number.isFinite(value) && value >= (field.min ?? -Infinity) && value <= (field.max ?? Infinity)
        if (typeof value !== "string") return false
        if (field.type === "date") return /^\d{4}-\d{2}-\d{2}$/.test(value)
        if (field.type === "time") return /^\d{2}:\d{2}(:\d{2}(\.\d+)?)?$/.test(value)
        if (field.type === "datetime") return /^\d{4}-\d{2}-\d{2}[ T]\d{2}:\d{2}/.test(value)
        return value.length >= (field.min_length || 0) && value.length <= (field.max_length ?? 1024)
    }
    onTargetKeyChanged: { submittedDraft = null; draft = ({}) }
    Connections {
        target: editor.tile
        function onActionCompleted(ok) {
            if (ok && editor.submittedDraft === editor.draft)
                editor.draft = ({})
            editor.submittedDraft = null
        }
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
                editor.draft = Object.assign({}, editor.draft, {[name]: value === undefined && editor.textValue ? "" : value})
        }
    }
    QuietButton {
        objectName: "desktopApply-" + editor.action.id
        text: editor.action.label || qsTr("Apply")
        compact: true
        enabled: editor.mayWrite && Object.keys(editor.draft).length > 0 && editor.fields.every(field => editor.validField(field))
        onClicked: if (enabled) {
            if (editor.tile.runEntityAction(editor.action, editor.values, false) && editor.tile.pending)
                editor.submittedDraft = editor.draft
        }
    }
}
