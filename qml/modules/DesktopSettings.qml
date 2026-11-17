import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ModuleCard {
    id: card
    readonly property var desktop: controller.desktop
    moduleKey: "desktop"
    heading: "WHAT Desktop"
    summary: "A customisable canvas with widgets, profiles and animated navigation"
    keywords: "what desktop chuffhud canvas widgets profiles home jump links grid colours icons zoom"
    toggleHelp: "Enable and open WHAT Desktop. Disabling closes its canvas and keeps your profiles. It has no background canvas or writer while closed."

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Right-click the canvas or use + to add widgets. Use Edit / Done on the right panel to move and resize widgets. Shift-drag pans; Ctrl+wheel zooms. Each profile has one Home marker and any number of jump links."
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
        ToolTip.text: "Otherwise the canvas stays with your desktop, below other apps, and leaves the Windows taskbar available. Its taskbar button brings it forward for editing."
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
        text: "The full WHAT configuration export includes every Desktop profile. Use Export Profile in Desktop to share one layout independently. The Performance widget measures this canvas's rendering rate and deliberately renders continuously while visible."
    }
}
