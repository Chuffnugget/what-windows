import QtQuick
import "../../../controls"

ValueSlider {
    id: control
    property real reading: from
    property string targetKey: ""
    signal committed(real level)

    property bool editingLevel: false
    property real editedLevel: 0
    property string editingTarget: ""
    compact: true
    Binding {
        target: control
        property: "value"
        value: control.reading
        when: !control.pressed
        restoreMode: Binding.RestoreNone
    }

    // Remember the released level even if Home Assistant updates the value mid-drag.
    onPressedChanged: {
        if (pressed) {
            editingTarget = targetKey;
            editingLevel = false;
        } else if (editingLevel) {
            editingLevel = false;
            if (enabled && editingTarget === targetKey)
                committed(editedLevel);
        }
    }
    onMoved: {
        if (pressed) {
            editingLevel = true;
            editedLevel = value;
        } else if (enabled) {
            committed(value);
        }
    }
}
