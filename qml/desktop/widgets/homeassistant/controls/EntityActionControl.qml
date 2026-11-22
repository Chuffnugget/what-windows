import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"
import "EntityPresentation.js" as Presentation

Loader {
    id: control
    required property var tile
    required property var action
    readonly property var spec: action.fields?.[0] || ({})
    property bool useActionTarget: false
    readonly property var row: (useActionTarget ? tile?.actionRow : tile?.displayRow) || ({})
    readonly property var current: active && tile ? tile.previewValue(action, spec.name, Presentation.fieldValue(row, spec.name)) : undefined
    readonly property bool mayWrite: !!tile && tile.canAct && !!action.id && !!tile.grantedEntityAction(action)
    readonly property string targetKey: JSON.stringify([tile?.actionContext || "", Presentation.key(action)])
    readonly property string kind: Presentation.typeFor(action, row)
    active: !!action.id
    sourceComponent: kind === "slider" ? sliderField : kind === "select" ? optionsField : kind === "range" ? rangeField
                     : kind === "boolean" ? booleanField : entryField

    function send(value) {
        if (!mayWrite) return
        const data = {}
        data[spec.name] = value
        if (useActionTarget) tile.run(action, data, false)
        else tile.runEntityAction(action, data)
    }
    Component {
        id: sliderField
        ColumnLayout {
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                PanelLabel { Layout.fillWidth: true; text: control.action.label || "" }
                PanelLabel {
                    color: Theme.ink
                    text: Presentation.displayNumber(control.row, control.spec.name, level.pressed ? level.value : control.current)
                }
            }
            LightLevelSlider {
                id: level
                objectName: "desktopSlider-" + control.action.id
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                enabled: control.mayWrite
                Accessible.name: control.action.label || ""
                from: control.spec.min ?? 0
                to: control.spec.max ?? 1
                stepSize: control.spec.step ?? 0
                targetKey: control.targetKey
                reading: Presentation.validNumber(control.current) ? Number(control.current) : from
                onCommitted: value => { if (enabled) control.send(value) }
            }
        }
    }
    Component {
        id: optionsField
        ColumnLayout {
            spacing: 1
            PanelLabel { Layout.fillWidth: true; text: control.action.label || "" }
            ChoiceBox {
                id: choices
                objectName: "desktopSelect-" + control.action.id
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                implicitHeight: Theme.compactHeight
                Accessible.name: control.action.label || ""
                enabled: control.mayWrite
                readonly property string optionList: JSON.stringify(Array.from(control.spec.options || []))
                model: JSON.parse(optionList)
                currentIndex: model.indexOf(control.current)
                displayText: currentIndex >= 0 ? currentText : qsTr("Choose an option")
                onActivated: index => { if (enabled && index >= 0 && index < model.length) control.send(model[index]) }
            }
        }
    }
    Component {
        id: booleanField
        OptionCheckBox {
            objectName: "desktopBool-" + control.action.id
            implicitHeight: Theme.compactHeight
            enabled: control.mayWrite
            text: control.action.label || ""
            checked: control.current === true
            nextCheckState: () => checkState // The entity stream owns the displayed value.
            onClicked: if (enabled) control.send(control.current !== true)
        }
    }
    Component {
        id: rangeField
        EntityRangeControl {
            action: control.action
            tile: control.tile
            mayWrite: control.mayWrite
        }
    }
    Component {
        id: entryField
        EntityValueEditor {
            action: control.action
            tile: control.tile
            mayWrite: control.mayWrite
        }
    }
}
