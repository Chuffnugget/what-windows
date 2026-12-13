import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ModuleCard {
    id: card
    readonly property var desktop: controller.desktop
    moduleKey: "desktop"
    heading: "WHAT Desktop"
    summary: "Desktop widgets for your Home Assistant installations and local profiles"
    keywords: "what desktop chuffhud canvas widgets profiles home assistant entities actions sensors lights jump links grid colours icons zoom display screen monitor"
    toggleHelp: "Enable and open WHAT Desktop. Disabling closes its canvas and keeps your profiles. It has no background canvas or writer while closed."

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Right-click the canvas or use + to add widgets. Use Edit / Done to move and resize them. Shift-drag pans and Ctrl+wheel zooms. Each profile has one Home marker and can have multiple jump links."
    }
    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Choose a home and an entity to use it on your desktop. Pairing enables its supported controls by default. To limit this PC’s access, open Settings > Devices & services > WHAT in that home, then choose Configure for this PC."
    }
    CheckBox {
        text: "Open Desktop with WHAT"
        checked: card.desktop.openOnStart
        onToggled: card.desktop.openOnStart = checked
        ToolTip.text: "Open the canvas when WHAT starts, only while this module is enabled."
    }
    CheckBox {
        text: "Open in a Normal Window"
        checked: card.desktop.windowed
        onToggled: card.desktop.windowed = checked
        ToolTip.text: "With this off, the canvas stays with your desktop and leaves the Windows taskbar available. Select Desktop in WHAT’s sidebar to bring it forward."
    }
    RowLayout {
        Layout.fillWidth: true
        HintLabel {
            id: monitorLabel
            text: qsTr("Desktop monitor")
        }
        ChoiceBox {
            objectName: "desktopMonitor"
            Layout.fillWidth: true
            Accessible.name: monitorLabel.text
            model: card.desktop.monitors
            textRole: "label"
            valueRole: "id"
            currentIndex: card.desktop.monitors.findIndex(item => item.id === card.desktop.monitor)
            onActivated: card.desktop.monitor = currentValue
            ToolTip.text: qsTr("Move the canvas to this monitor. If it disconnects, the canvas uses the primary monitor until it returns.")
        }
    }
    RowLayout {
        ActionButton {
            objectName: "desktopOpen"
            text: "Open Desktop"
            enabled: card.desktop.enabled
            onClicked: card.desktop.open()
        }
        QuietButton {
            text: "Close Desktop"
            enabled: card.desktop.running
            onClicked: card.desktop.close()
        }
    }
    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WrapAnywhere
        text: "Profiles: " + card.desktop.profileDirectory
    }
    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "The full WHAT configuration export includes every Desktop profile. Use Export Profile in Desktop to share one layout independently. Select Start benchmark in the Performance widget to measure the canvas frame rate. Continuous rendering stops when you stop the benchmark or hide the widget."
    }
}
