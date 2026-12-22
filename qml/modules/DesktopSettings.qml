import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ModuleCard {
    id: card
    readonly property var desktop: controller.desktop
    moduleKey: "desktop"
    dirty: hotkeyInput.text !== hotkeyInput.savedHotkey
    onDiscardRequested: hotkeyInput.text = hotkeyInput.savedHotkey
    heading: "WHAT Desktop"
    summary: "Desktop widgets for your Home Assistant installations and local profiles"
    keywords: "what desktop chuffhud canvas widgets profiles home assistant entities actions sensors lights jump links grid colours icons zoom display screen monitor global hotkey keyboard shortcut"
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
        ToolTip.text: "With this off, the canvas opens behind your other windows. Use the Desktop hotkey or Bring Desktop to Front in the tray menu to show it over your apps."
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
        Layout.fillWidth: true
        HintLabel {
            id: hotkeyLabel
            text: qsTr("Desktop hotkey")
        }
        InputField {
            id: hotkeyInput
            objectName: "desktopHotkey"
            Layout.fillWidth: true
            Accessible.name: hotkeyLabel.text
            maximumLength: 80
            placeholderText: savedHotkey.length ? qsTr("Apply to disable") : qsTr("Disabled")
            ToolTip.text: qsTr("Type a shortcut such as Ctrl+Alt+D. Combine Ctrl, Alt or Meta (Windows) with a letter, digit, F1–F24 or Space. You can also add Shift.")

            // Several settings share configurationChanged. Only refresh when the saved hotkey changes.
            readonly property string savedHotkey: card.desktop.hotkey
            onSavedHotkeyChanged: text = savedHotkey
            onAccepted: if (applyHotkey.enabled) applyHotkey.click()
        }
        QuietButton {
            objectName: "desktopHotkeyClear"
            text: qsTr("Clear")
            enabled: hotkeyInput.text.length > 0
            ToolTip.text: qsTr("Clear the field, then select Apply to disable the hotkey.")
            onClicked: {
                hotkeyInput.clear();
                hotkeyInput.forceActiveFocus();
            }
        }
        ActionButton {
            id: applyHotkey
            objectName: "desktopHotkeyApply"
            text: qsTr("Apply")
            enabled: hotkeyInput.text !== hotkeyInput.savedHotkey || card.desktop.hotkeyError.length > 0
            onClicked: {
                if (card.desktop.setHotkey(hotkeyInput.text.trim()))
                    hotkeyInput.text = hotkeyInput.savedHotkey;
            }
        }
    }
    HintLabel {
        objectName: "desktopHotkeyError"
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.warning
        visible: text.length > 0
        text: card.desktop.hotkeyError
    }
    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: !hotkeyInput.savedHotkey
            ? qsTr("Type a shortcut such as Ctrl+Alt+D and select Apply to bring Desktop forward from any app.")
            : card.desktop.windowed
            ? qsTr("Press %1 from any app to bring Desktop forward. Press it again to minimise the window.").arg(hotkeyInput.savedHotkey)
            : qsTr("Press %1 from any app to bring Desktop forward. Press it again or press Escape to return to your previous app.").arg(hotkeyInput.savedHotkey)
    }
    RowLayout {
        ActionButton {
            objectName: "desktopOpen"
            text: "Open Desktop"
            enabled: card.desktop.enabled
            onClicked: card.desktop.open(card.desktop.windowed)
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
