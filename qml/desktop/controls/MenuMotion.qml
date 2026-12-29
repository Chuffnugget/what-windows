import QtQuick

QtObject {
    id: root
    required property Item targetItem
    required property real reveal
    property real intensity: 1
    property real phasePower: 1
    // On the software renderer moving vector glyphs can paint beyond a
    // drawer's clip. Composite that drawer as a single image during travel.
    property bool slidingDrawer: false
    readonly property bool software: !!targetItem && targetItem.GraphicsInfo.api === GraphicsInfo.Software
    readonly property bool active: targetItem && targetItem.visible && Theme.menuAnimations
                                   && reveal < 1 && (software ? slidingDrawer : reveal > 0)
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
        value: root.software ? null : root.distortion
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
