import QtQuick
import QtQuick.Controls.Basic

Button {
    id: quiet
    Accessible.name: quiet.text

    ToolTip.delay: Theme.toolTipDelay
    ToolTip.timeout: Theme.toolTipTimeout
    property bool compact: false
    property string glyph: ""
    implicitHeight: compact ? Theme.compactHeight : Theme.controlHeight
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    horizontalPadding: compact ? Theme.spaceS : Theme.spaceM
    hoverEnabled: true
    ToolTip.visible: (hovered || visualFocus) && ToolTip.text.length > 0

    background: Rectangle {
        radius: Theme.cornerRadius
        border.width: quiet.visualFocus ? Theme.focusStroke : 1
        color: !quiet.enabled ? "transparent" : quiet.down ? Theme.pressed : quiet.hovered ? Theme.hover : quiet.checked ? Theme.selected : "transparent"
        border.color: quiet.visualFocus ? Theme.focusRing : "transparent"
    }

    contentItem: Item {
        readonly property bool hasGlyph: quiet.glyph.length > 0

        implicitWidth: hasGlyph ? 18 : label.implicitWidth
        implicitHeight: Math.max(18, label.implicitHeight)

        Text {
            font.family: Theme.fontFamily
            id: label
            textFormat: Text.PlainText

            anchors.fill: parent
            visible: !parent.hasGlyph
            text: quiet.text
            elide: Text.ElideRight
            maximumLineCount: 1
            color: !quiet.enabled ? Theme.muted : quiet.checked || quiet.hovered ? Theme.accent : Theme.secondary
            font.pixelSize: quiet.compact ? Theme.fontCaption : Theme.fontBody
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        Glyph {
            anchors.centerIn: parent
            visible: parent.hasGlyph
            name: quiet.glyph
            ink: !quiet.enabled ? Theme.muted : quiet.checked || quiet.hovered ? Theme.accent : Theme.secondary
            width: Math.min(18, quiet.availableHeight)
            height: width
            opacity: quiet.enabled ? 1 : 0.4
        }
    }
}
