import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ".."
import "../Bindings.js" as Bindings
import "../../../controls"

DetailView {
    id: weather
    kind: "weather"
    intervalMs: 900000
    readonly property var attrs: tile?.displayRow?.attributes || ({})
    readonly property string unit: attrs.temperature_unit || ""
    readonly property bool daily: {
        const rows = detailData.forecast || [];
        if (attrs.supported_features !== undefined) return (Number(attrs.supported_features) & 1) !== 0;
        return rows.length >= 2 && Date.parse(rows[1].datetime) - Date.parse(rows[0].datetime) >= 23 * 3600000;
    }
    function conditionName(value) {
        const names = {partlycloudy: qsTr("Partly cloudy"), "clear-night": qsTr("Clear night"),
            "lightning-rainy": qsTr("Thunderstorms"), "snowy-rainy": qsTr("Sleet"), "windy-variant": qsTr("Windy")};
        const valueText = String(value || "");
        return names[valueText] || (valueText.charAt(0).toUpperCase() + valueText.slice(1));
    }
    function conditionIcon(value) {
        const icons = {partlycloudy:"partly-cloudy", "clear-night":"night", "windy-variant":"windy",
            "snowy-rainy":"snowy-rainy", exceptional:"cloudy-alert"};
        return "mdi:weather-" + (icons[value] || value || "cloudy");
    }
    RowLayout {
        Layout.fillWidth: true
        visible: !!weather.tile?.hasReading
        Glyph {
            implicitWidth: 30; implicitHeight: 30
            name: weather.conditionIcon(weather.tile?.displayRow?.state)
            ink: Theme.warning
            iconLibrary: weather.tile?.iconLibrary ?? null
        }
        ReadingLabel {
            Layout.fillWidth: true
            text: weather.attrs.temperature != null ? Bindings.readable(weather.attrs.temperature, weather.tile?.widgetSettings?.decimals) + weather.unit : weather.conditionName(weather.tile?.valueText)
        }
        PanelLabel {
            visible: weather.attrs.temperature != null
            Layout.maximumWidth: weather.width / 2
            text: weather.conditionName(weather.tile?.displayRow?.state)
            elide: Text.ElideRight
            maximumLineCount: 1
        }
    }
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: weather.detailData.forecast || []
        ScrollBar.vertical: ScrollBar { id: bar }
        delegate: RowLayout {
            id: day
            required property var modelData
            width: Math.max(0, list.width - (bar.visible ? bar.width : 0))
            height: 29
            spacing: Theme.spaceS
            PanelLabel {
                Layout.preferredWidth: weather.daily ? 68 : 75
                text: Qt.formatDateTime(new Date(day.modelData.datetime), weather.daily ? "ddd d MMM" : "ddd hh:mm")
                color: Theme.ink
            }
            Glyph {
                implicitWidth: 16; implicitHeight: 16
                name: weather.conditionIcon(day.modelData.condition)
                ink: Theme.secondary
                iconLibrary: weather.tile?.iconLibrary ?? null
            }
            PanelLabel { Layout.fillWidth: true; maximumLineCount: 1; elide: Text.ElideRight; text: weather.conditionName(day.modelData.condition) }
            PanelLabel {
                text: day.modelData.temperature == null ? "—"
                    : Bindings.readable(day.modelData.temperature, weather.tile?.widgetSettings?.decimals) + weather.unit
                color: Theme.ink
                font.weight: Font.DemiBold
            }
        }
        PanelLabel { visible: weather.ready && !weather.pending && !weather.message && !list.count; text: qsTr("No forecast available") }
    }
}
