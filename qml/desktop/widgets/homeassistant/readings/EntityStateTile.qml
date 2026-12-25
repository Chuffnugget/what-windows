import QtQuick
import QtQuick.Layouts
import ".."
import "../details"
import "../Bindings.js" as Bindings
import "../controls/EntityPresentation.js" as Presentation
import "../../../controls"

ColumnLayout {
    id: reading
    property var tile: null
    readonly property var row: tile?.displayRow || ({})
    readonly property var attrs: row.attributes || ({})
    readonly property bool numericSensor: row.domain === "sensor" && !!tile?.hasReading
        && Presentation.validNumber(row.state)
    readonly property var keys: Object.keys(attrs).filter(key => key !== "unit_of_measurement"
        && attrs[key] !== null && attrs[key] !== undefined && formatAttribute(attrs[key]) !== "").sort()
    property string panel: ""
    spacing: Theme.spaceXs

    function formatAttribute(value) {
        if (typeof value === "number") return Bindings.readable(value);
        if (typeof value === "object")
            return value && typeof value.length === "number" ? Array.from(value).join(", ") : "";
        return value === null || value === undefined ? "" : String(value);
    }
    function stateText() {
        if (row.available && row.state === "unknown") {
            if (row.domain === "event") return qsTr("No events yet");
            if (row.domain === "notify") return qsTr("No notifications sent yet");
            if (row.domain === "button" || row.domain === "input_button") return qsTr("Never pressed");
            if (row.domain === "scene") return qsTr("Never activated");
        }
        if (!tile?.hasReading) return "";
        if (row.domain === "binary_sensor" && !tile?.sourceBinding?.attribute && ["on","off"].includes(row.state))
            return Presentation.binaryState(row);
        if (row.domain === "person" || row.domain === "device_tracker") {
            if (row.state === "home") return qsTr("Home");
            if (row.state === "not_home") return qsTr("Away");
        }
        if (row.domain === "event" && attrs.event_type) return String(attrs.event_type);
        return tile.valueText;
    }
    Item { Layout.fillHeight: true; visible: !reading.panel }
    Loader {
        id: faceLoader
        Layout.fillWidth: true
        active: !reading.tile?.sourceBinding?.attribute && Presentation.hasDeviceFace(reading.row.domain) && !!reading.tile?.hasReading
        visible: active
        sourceComponent: DeviceFace { tile: reading.tile }
    }
    ReadingLabel {
        objectName: "desktopEntityReading"
        Layout.fillWidth: true
        visible: !faceLoader.active && !!text
        text: reading.stateText()
        wrapMode: Text.Wrap
        font.pixelSize: reading.height < 68 ? Theme.fontHeading : Theme.readingSize(reading.height)
        color: Theme.ink
        maximumLineCount: 2
        elide: Text.ElideRight
    }
    RowLayout {
        Layout.fillWidth: true
        visible: reading.numericSensor || reading.keys.length > 0
        QuietButton {
            compact: true
            visible: reading.numericSensor
            text: reading.panel === "history" ? qsTr("Hide history") : qsTr("History")
            onClicked: reading.panel = reading.panel === "history" ? "" : "history"
        }
        QuietButton {
            compact: true
            objectName: "desktopEntityShowAttributes"
            visible: reading.keys.length > 0
            text: reading.panel === "attributes" ? qsTr("Hide attributes") : qsTr("Attributes")
            onClicked: reading.panel = reading.panel === "attributes" ? "" : "attributes"
        }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        active: reading.numericSensor && reading.panel === "history"
        visible: active
        sourceComponent: HistoryTile { tile: reading.tile; showReading: false }
    }
    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: reading.panel === "attributes"
        clip: true
        model: visible ? reading.keys : []
        delegate: RowLayout {
            id: attributeRow
            required property string modelData
            width: ListView.view.width
            spacing: Theme.spaceM
            PanelLabel {
                Layout.preferredWidth: attributeRow.width * 0.42
                text: attributeRow.modelData.replace(/_/g, " ")
            }
            PanelLabel {
                Layout.fillWidth: true
                text: reading.formatAttribute(reading.attrs[attributeRow.modelData])
                color: Theme.ink
                horizontalAlignment: Text.AlignRight
            }
        }
    }
    Item { Layout.fillHeight: true; visible: !reading.panel }
}
