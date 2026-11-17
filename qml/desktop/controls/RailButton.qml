import QtQuick
import QtQuick.Controls.Basic

Button {
    id: button
    property string glyph: "add"
    implicitWidth: 40
    implicitHeight: 36
    hoverEnabled: true
    Accessible.name: text
    ToolTip.text: text
    ToolTip.visible: hovered || visualFocus
    ToolTip.delay: Theme.toolTipDelay
    ToolTip.timeout: Theme.toolTipTimeout
    background: Rectangle {
        radius: Theme.cornerRadius
        color: button.down ? Theme.pressed : button.hovered ? Theme.hover : button.checked ? Theme.selected : "transparent"
        border.color: button.checked || button.hovered || button.down || button.visualFocus ? Theme.accent : "transparent"
    }
    contentItem: Item {
        Glyph {
            anchors.centerIn: parent
            name: button.glyph
            ink: button.checked || button.hovered || button.down ? Theme.accent : Theme.secondary
            opacity: button.enabled ? 1 : 0.35
        }
    }
}
