import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Button {
    id: control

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
        // Keep disabled labels opaque; fading dark text on an accent fill loses contrast.
        color: !control.enabled ? Theme.inset : control.primary ? (control.down ? Theme.brand : control.hovered ? Theme.accentHover : Theme.accent) : (control.down ? Theme.pressed : control.hovered ? Theme.hover : control.checked ? Theme.selected : Theme.button)
        border.color: !control.enabled ? Theme.separator : (control.visualFocus || control.checked || control.hovered) ? Theme.accent : control.primary ? "transparent" : Theme.outline
    }

    contentItem: RowLayout {
        spacing: 8
        Glyph {
            visible: control.glyph.length > 0
            name: control.glyph
            ink: !control.enabled ? Theme.muted : control.primary ? Theme.accentText : Theme.ink
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
        }
        Text {
            font.family: Theme.fontFamily
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: control.text
            color: !control.enabled ? Theme.muted : control.primary ? Theme.accentText : Theme.ink
            font.pixelSize: control.compact ? Theme.fontCaption : Theme.fontBody
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }
}
