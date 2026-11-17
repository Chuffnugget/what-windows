import QtQuick
import QtQuick.Controls.Basic

MenuItem {
    id: control
    implicitHeight: Theme.controlHeight
    leftPadding: Theme.spaceM
    rightPadding: Theme.spaceM
    contentItem: Text {
        font.family: Theme.fontFamily
        text: control.text
        textFormat: Text.PlainText
        color: control.enabled ? Theme.ink : Theme.muted
        font.pixelSize: Theme.fontBody
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: Theme.cornerRadius
        color: control.enabled && control.highlighted ? Theme.hover : "transparent"
        border.width: control.visualFocus ? 1 : 0
        border.color: Theme.accent
    }
}
