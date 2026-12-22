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
    readonly property real reading: {
        if (!tile) return NaN;
        const value = tile.previewValue(tile.descriptor, spec.name, Presentation.fieldValue(tile.actionRow, spec.name));
        return Presentation.validNumber(value) ? Number(value) : NaN;
    }
    spacing: Theme.spaceXs
    ReadingLabel {
        Layout.fillWidth: true
        text: slider.pressed ? Number(slider.value.toFixed(3)).toLocaleString() : root.tile && root.tile.hasReading ? root.tile.valueText : "—"
    }
    LightLevelSlider {
        id: slider
        objectName: "desktopEntitySlider"
        Layout.fillWidth: true
        compact: root.height < 94
        from: Number(root.spec.min ?? 0); to: Number(root.spec.max ?? 100); stepSize: Number(root.spec.step ?? 1)
        enabled: !!root.tile && root.tile.canAct && !!root.spec.name
        Accessible.name: root.spec.label || qsTr("Value")
        positionKnown: Number.isFinite(root.reading)
        reading: positionKnown ? root.reading : from
        targetKey: root.tile?.actionContext || ""
        onCommitted: level => {
            if (enabled) root.tile.run(root.tile.descriptor, Bindings.actionInput(root.spec.name, level));
        }
    }
    RowLayout {
        visible: root.height >= 91
        Layout.fillWidth: true
        PanelLabel { text: String(slider.from) }
        Item { Layout.fillWidth: true }
        PanelLabel { text: String(slider.to) }
    }
}
