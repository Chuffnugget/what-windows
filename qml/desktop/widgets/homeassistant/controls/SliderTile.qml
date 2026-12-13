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
        if (!tile) return 0;
        const value = tile.previewValue(tile.descriptor, spec.name, Presentation.fieldValue(tile.actionRow, spec.name));
        const n = value === undefined || value === null || value === "" ? NaN : Number(value);
        return Number.isFinite(n) ? n : Number(spec.min || 0);
    }
    ReadingLabel {
        Layout.fillWidth: true
        text: slider.pressed ? Number(slider.value.toFixed(3)).toLocaleString() : root.tile && root.tile.hasReading ? root.tile.valueText : "—"
    }
    LightLevelSlider {
        id: slider
        objectName: "desktopEntitySlider"
        Layout.fillWidth: true
        compact: false
        from: Number(root.spec.min ?? 0); to: Number(root.spec.max ?? 100); stepSize: Number(root.spec.step ?? 1)
        enabled: !!root.tile && root.tile.canAct && !!root.spec.name
        Accessible.name: root.spec.label || qsTr("Value")
        reading: root.reading
        targetKey: root.tile?.actionContext || ""
        onCommitted: level => {
            if (enabled) root.tile.run(root.tile.descriptor, Bindings.actionInput(root.spec.name, level));
        }
    }
    RowLayout {
        Layout.fillWidth: true
        PanelLabel { text: String(slider.from) }
        Item { Layout.fillWidth: true }
        PanelLabel { text: String(slider.to) }
    }
}
