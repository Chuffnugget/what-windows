import QtQuick

Item {
    id: glow
    property bool active: false
    property real spread: 0
    property real strength: 0
    function animate() {
        spreadAnimation.stop();
        strengthAnimation.stop();
        spreadAnimation.to = active ? 1 : 0;
        spreadAnimation.duration = active ? 420 : 360;
        strengthAnimation.to = active ? 1 : 0;
        strengthAnimation.duration = active ? 220 : 360;
        strengthAnimation.easing.type = active ? Easing.OutCubic : Easing.InCubic;
        spreadAnimation.start();
        strengthAnimation.start();
    }
    onActiveChanged: animate()
    Component.onCompleted: if (active)
        animate()
    NumberAnimation {
        id: spreadAnimation
        target: glow
        property: "spread"
        easing.type: Easing.InOutCubic
    }
    NumberAnimation {
        id: strengthAnimation
        target: glow
        property: "strength"
    }
}
