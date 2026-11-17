// qml/GraphHUD.qml
import QtQuick
import QtQuick.Controls.Basic
import "controls"

Item {
    id: hud
    property real offsetX: 0
    property real offsetY: 0
    property real zoom: 1.0

    height: Theme.controlHeight

    Rectangle {
        anchors.fill: parent
        radius: Theme.cornerRadius
        color: Theme.sidebar
        border.color: Theme.outline
        border.width: 1
    }

    Row {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 14

        Label {
            text: "X: " + Math.round(hud.offsetX)
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
        }
        Label {
            text: "Y: " + Math.round(hud.offsetY)
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
        }
        Label {
            text: "Zoom: " + hud.zoom.toFixed(3)
            color: Theme.secondary
            font.pixelSize: Theme.fontCaption
        }
    }
}
