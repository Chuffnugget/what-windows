import QtQuick
import QtQuick.Layouts
import ".."
import "EntityPresentation.js" as Presentation
import "../Bindings.js" as Bindings
import "../../../controls"

ColumnLayout {
    id: root
    property var tile: null
    readonly property var spec: tile ? tile.primaryField : ({})
    ReadingLabel {
        Layout.fillWidth: true
        visible: !root.tile?.editsDisplayedState || !root.spec.options?.includes(root.tile.actionRow.state)
        text: root.tile?.hasReading ? root.tile.valueText : "—"
    }
    ChoiceBox {
        Layout.fillWidth: true
        objectName: "desktopEntityChoice"
        visible: !!root.spec.name
        readonly property string optionList: JSON.stringify(Array.from(root.spec.options || []))
        model: JSON.parse(optionList)
        currentIndex: root.tile ? model.indexOf(Presentation.fieldValue(root.tile.actionRow, root.spec.name)) : -1
        displayText: currentIndex < 0 ? qsTr("Choose an option") : currentText
        enabled: !!root.tile && root.tile.canAct && !!root.spec.name
        Accessible.name: root.spec.label || qsTr("Option")
        onActivated: index => root.tile.run(root.tile.descriptor, Bindings.actionInput(root.spec.name, model[index]))
    }
}
