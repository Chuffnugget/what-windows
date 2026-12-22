import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Button {
    id: control
    Accessible.name: control.text

    ToolTip.delay: Theme.toolTipDelay
    ToolTip.timeout: Theme.toolTipTimeout
    ToolTip.visible: (hovered || visualFocus) && ToolTip.text.length > 0
    property string glyph: ""
    property bool primary: false
    property bool compact: false
    hoverEnabled: true
    implicitHeight: compact ? Theme.compactHeight : Theme.controlHeight
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    leftPadding: compact ? Theme.spaceS : Theme.spaceM
    rightPadding: leftPadding

    background: Rectangle {
        radius: Theme.cornerRadius
        border.width: control.visualFocus ? Theme.focusStroke : 1
        // Keep disabled labels opaque; fading dark text on an accent fill loses contrast.
        color: !control.enabled ? Theme.inset : control.primary ? (control.down ? Theme.brand : control.hovered ? Theme.accentHover : Theme.accent) : (control.down ? Theme.pressed : control.hovered ? Theme.hover : control.checked ? Theme.selected : Theme.button)
        border.color: control.visualFocus ? Theme.focusRing : !control.enabled ? Theme.separator : (control.checked || control.hovered) ? Theme.accent : control.primary ? "transparent" : Theme.outline
    }

    contentItem: Item {
        implicitWidth: group.implicitWidth
        implicitHeight: group.implicitHeight
        RowLayout {
            id: group
            anchors.centerIn: parent
            width: Math.min(parent.width, implicitWidth)
            spacing: Theme.spaceS
            Glyph {
                visible: !!control.glyph
                name: control.glyph
                ink: !control.enabled ? Theme.muted : control.primary ? Theme.accentText : Theme.ink
                Layout.preferredWidth: 17
                Layout.preferredHeight: 17
            }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                visible: !!text
                textFormat: Text.PlainText
                text: control.text
                color: !control.enabled ? Theme.muted : control.primary ? Theme.accentText : Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: control.compact ? Theme.fontCaption : Theme.fontBody
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
        }
    }
}
