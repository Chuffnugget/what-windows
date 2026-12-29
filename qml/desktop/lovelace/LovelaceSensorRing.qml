pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import "../controls"
import "../widgets/homeassistant/controls/EntityPresentation.js" as Presentation
import "LeafCards.js" as Cards

Item {
    id: meter
    objectName: "communitySensorRing"
    required property var sample
    required property color accent
    required property string caption
    readonly property bool valid: sample.available !== false && !!sample.entity_id
        && Presentation.validNumber(sample.state)
    readonly property real fraction: valid && sample.unit === "%"
        ? Math.max(0, Math.min(1, Number(sample.state) / 100)) : 0
    readonly property string valueText: valid ? Cards.state({}, sample) : "—"
    readonly property int diameter: Math.max(0, Math.floor(Math.min(width, height, 260)))
    readonly property int pen: Math.max(3, Math.round(diameter * .066))
    Accessible.role: Accessible.Graphic
    Accessible.name: [caption, valueText].filter(Boolean).join(" · ")

    Item {
        anchors.centerIn: parent
        width: meter.diameter
        height: width
        visible: width >= 38
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "transparent"
            border.width: meter.pen
            border.color: Theme.outline
            antialiasing: true
        }
        Shape {
            anchors.fill: parent
            visible: meter.fraction > 0
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: meter.accent
                strokeWidth: meter.pen
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: meter.diameter / 2
                    centerY: centerX
                    radiusX: Math.max(0, (meter.diameter - meter.pen) / 2)
                    radiusY: radiusX
                    startAngle: -90
                    sweepAngle: meter.fraction * 360
                }
            }
        }
        Column {
            anchors.centerIn: parent
            width: parent.width * .73
            spacing: 1
            PanelLabel {
                width: parent.width
                visible: meter.diameter >= 100 && !!text
                text: meter.caption
                textFormat: Text.PlainText
                color: Theme.secondary
                font.pixelSize: Math.min(Theme.fontBody, Math.max(10, Math.round(meter.diameter * .08)))
                horizontalAlignment: Text.AlignHCenter
                maximumLineCount: 1
                elide: Text.ElideRight
            }
            PanelLabel {
                width: parent.width
                text: meter.valueText
                textFormat: Text.PlainText
                font.weight: Font.DemiBold
                font.pixelSize: Math.round(Math.max(12, meter.diameter * .19))
                font.features: ({"tnum": 1})
                minimumPixelSize: 10
                fontSizeMode: Text.HorizontalFit
                maximumLineCount: 1
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                color: Theme.ink
            }
        }
    }
}
