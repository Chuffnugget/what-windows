import QtQuick
import QtQuick.Layouts
import ".."
import "../controls/EntityPresentation.js" as Presentation
import "../../../controls"

ColumnLayout {
    id: gauge
    property var tile: null
    readonly property var attrs: tile?.displayRow?.attributes || ({})
    readonly property real lower: Number(tile?.widgetSettings?.gaugeMin ?? attrs.min ?? 0)
    readonly property real upper: Number(tile?.widgetSettings?.gaugeMax ?? attrs.max ?? 100)
    readonly property bool valid: !!tile?.hasReading && Presentation.validNumber(tile.value) && upper > lower
    readonly property real fraction: valid ? Math.min(1, Math.max(0, (Number(tile.value) - lower) / (upper - lower))) : 0
    spacing: Theme.spaceXs
    ReadingLabel { Layout.fillWidth: true; text: gauge.valid ? gauge.tile.valueText : "—"; font.pixelSize: Theme.readingSize(gauge.height) }
    RowLayout {
        Layout.fillWidth: true
        spacing: 3
        Repeater {
            model: 20
            Rectangle {
                required property int index
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                implicitHeight: gauge.height > 112 ? 14 : 9
                radius: 2
                color: Theme.outline
                Rectangle {
                    height: parent.height
                    width: parent.width * Math.min(1,Math.max(0,gauge.fraction * 20 - index))
                    radius: 2
                    color: gauge.valid && Number.isFinite(gauge.tile?.widgetSettings?.warningThreshold)
                        && Number(gauge.tile.value) >= gauge.tile.widgetSettings.warningThreshold
                        ? Theme.warning : Theme.widgetIconColor(gauge.tile?.widgetSettings)
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        PanelLabel { text: Number(gauge.lower).toLocaleString(Qt.locale(), "g", 6) }
        Item { Layout.fillWidth: true }
        PanelLabel { text: Number(gauge.upper).toLocaleString(Qt.locale(), "g", 6) }
    }
}
