import QtQuick
import QtQuick.Controls.Basic

Menu {
    id: root
    popupType: Popup.Item
    property real reveal: 0
    opacity: reveal
    enter: Transition { NumberAnimation { target: root; property: "reveal"; to: 1; duration: Theme.menuAnimations ? 220 : 0; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { target: root; property: "reveal"; to: 0; duration: Theme.menuAnimations ? 180 : 0; easing.type: Easing.InCubic } }
    MenuMotion {
        objectName: "menuMotion"
        targetItem: root.contentItem
        reveal: root.reveal
    }
    implicitWidth: 240
    padding: Theme.spaceXs
    background: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.surface
        border.color: Theme.outline
    }
}
