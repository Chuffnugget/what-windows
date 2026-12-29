import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ModuleCard {
    id: obsSettings

    moduleKey: "obs"
    function useDetectedPort(value) {
        if (value >= port.from && value <= port.to)
            port.value = value;
    }
    heading: "OBS Studio"
    summary: "Monitor streams, recordings, scenes and rendering performance"
    keywords: "obs studio stream recording replay buffer virtual camera scene websocket fps skipped frames"
    dirty: port.value !== port.savedPort || password.length > 0
    onDiscardRequested: {
        port.value = port.savedPort;
        password.clear();
        result.text = "";
    }

    HintLabel {
        Layout.fillWidth: true
        text: obsSettings.controller.info.obsStatus
        wrapMode: Text.WordWrap
    }

    HintLabel {
        Layout.fillWidth: true
        text: "In OBS on this PC, open Tools → WebSocket Server Settings. Enable the server and copy its port and password here. WHAT reads status only."
        wrapMode: Text.WordWrap
    }

    RowLayout {
        HintLabel { text: "Local port" }
        NumberInput {
            id: port
            objectName: "obsPort"
            unit: ""
            // The shared UI snapshot can lag a successful Save.
            readonly property int storedPort: obsSettings.controller.info.obsPort
            property int savedPort: 0
            Component.onCompleted: {
                savedPort = storedPort;
                value = storedPort;
            }
            onStoredPortChanged: {
                if (!activeFocus && value === savedPort) value = storedPort;
                savedPort = storedPort;
            }
            from: 1
            to: 65535
        }
        InputField {
            id: password
            objectName: "obsPassword"
            Layout.fillWidth: true
            echoMode: TextInput.Password
            maximumLength: 1024
            Accessible.name: "OBS WebSocket password"
            placeholderText: obsSettings.controller.info.obsHasPassword ? "Keep saved password" : "WebSocket password"
            onAccepted: save.click()
        }
    }

    RowLayout {
        ActionButton {
            id: save
            objectName: "obsSave"
            text: obsSettings.controller.info.obsEnabled ? "Save and reconnect" : "Save settings"
            onClicked: obsSettings.apply(false)
        }
        ActionButton {
            text: "Forget password"
            visible: obsSettings.controller.info.obsHasPassword
            onClicked: obsSettings.apply(true)
        }
    }

    HintLabel {
        id: result
        visible: text.length > 0
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }

    function apply(clear) {
        if (controller.saveObs(port.value, password.text, clear)) {
            port.savedPort = port.value;
            password.clear();
            result.text = clear ? "Saved password removed." : "Settings saved on this PC.";
        } else {
            result.text = "Unable to save these settings. Check your port and password.";
        }
    }

    RowLayout {
        HintLabel { text: "Refresh status every"; Layout.fillWidth: true }
        PollingInput {
            controller: obsSettings.controller
            moduleKey: "obs"
            from: 500
            to: 60000
            stepSize: 500
        }
    }
}
