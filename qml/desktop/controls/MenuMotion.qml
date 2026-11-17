import QtQuick

QtObject {
    id: root
    required property Item targetItem
    required property real reveal
    property real intensity: 1
    property real phasePower: 1
    readonly property bool active: targetItem && targetItem.visible && Theme.menuAnimations
                                   && reveal > 0 && reveal < 1 && targetItem.GraphicsInfo.api !== GraphicsInfo.Software
    property Binding enabledBinding: Binding {
        target: root.targetItem
        property: "layer.enabled"
        value: root.active
    }
    property Binding smoothBinding: Binding {
        target: root.targetItem
        property: "layer.smooth"
        value: true
    }
    property Binding effectBinding: Binding {
        target: root.targetItem
        property: "layer.effect"
        value: root.distortion
    }
    property Component distortion: Component {
        ShaderEffect {
            property var source
            property real reveal: root.reveal
            property size contentSize: Qt.size(width, height)
            property real intensity: root.intensity
            property real phasePower: root.phasePower
            fragmentShader: "qrc:/what/desktop/shaders/menu-distortion.frag.qsb"
        }
    }
}
