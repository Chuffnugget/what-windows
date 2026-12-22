import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id: control
    font.family: Theme.fontFamily
    implicitWidth: 190
    implicitHeight: Theme.controlHeight
    leftPadding: Theme.spaceM
    rightPadding: 28
    hoverEnabled: true
    font.pixelSize: Theme.fontBody

    contentItem: Text {
        text: control.displayText
        textFormat: Text.PlainText
        font: control.font
        color: control.enabled ? Theme.ink : Theme.muted
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Glyph {
        x: control.width - width - Theme.spaceM
        y: (control.height - height) / 2
        width: 16
        height: 16
        name: "chevronDown"
        ink: control.enabled ? Theme.secondary : Theme.muted
    }
    background: Rectangle {
        radius: Theme.cornerRadius
        color: control.hovered ? Theme.hover : Theme.field
        border.width: control.visualFocus ? Theme.focusStroke : 1
        border.color: control.visualFocus ? Theme.focusRing : Theme.outline
    }
    delegate: ItemDelegate {
        id: row
        required property int index
        width: dropdown.availableWidth
        Accessible.name: control.textAt(index)
        height: Theme.controlHeight
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            text: control.textAt(index)
            textFormat: Text.PlainText
            color: index === control.currentIndex ? Theme.accent : Theme.ink
            font: control.font
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: Theme.cornerRadius
            color: row.highlighted ? Theme.hover : Theme.surface
        }
    }
    popup: GridPopup {
        id: dropdown
        isDropdown: true
        property real reveal: 0
        opacity: reveal
        enter: Transition { NumberAnimation { target: dropdown; property: "reveal"; to: 1; duration: Theme.menuAnimations ? 220 : 0; easing.type: Easing.OutCubic } }
        exit: Transition { NumberAnimation { target: dropdown; property: "reveal"; to: 0; duration: Theme.menuAnimations ? 180 : 0; easing.type: Easing.InCubic } }
        MenuMotion {
            objectName: "menuMotion"
            targetItem: dropdown.contentItem
            reveal: dropdown.reveal
        }

        y: control.height + Theme.spaceXs
        width: control.width
        padding: Theme.spaceXs
        implicitHeight: Math.min(300, contentItem.implicitHeight + padding * 2)
        background: Rectangle {
            radius: Theme.cornerRadius
            color: Theme.surface
            border.color: Theme.outline
        }
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            highlightMoveDuration: 0
            ScrollIndicator.vertical: ScrollIndicator {}
        }
    }
}
