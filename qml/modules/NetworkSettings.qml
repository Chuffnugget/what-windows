import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ModuleCard {
    id: networkSettings

    moduleKey: "network"
    heading: "PC connectivity"
    summary: "Check Internet access, network adapters, DNS and host latency"
    keywords: "pc connectivity network internet status IP address local LAN wifi gateway adapter DNS ping diagnostics tools"
    readonly property var status: controller.info
    property string error: ""

    HintLabel {
        text: networkSettings.status.networkStatus
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }

    GridLayout {
        columns: 2
        visible: networkSettings.status.networkAdapter.length > 0
        HintLabel { text: "Adapter" }
        HintLabel {
            text: networkSettings.status.networkAdapter
            textFormat: Text.PlainText
            color: Theme.ink
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
        }
        HintLabel { text: "Local IPv4" }
        HintLabel { text: networkSettings.status.networkAddress || "Unavailable"; color: Theme.ink }
        HintLabel { text: "Gateway" }
        HintLabel { text: networkSettings.status.networkGateway || "Unavailable"; color: Theme.ink }
        HintLabel { text: "DNS" }
        HintLabel { text: networkSettings.status.networkDns || "Unavailable"; color: Theme.ink }
    }

    RowLayout {
        HintLabel { text: "Refresh network status every"; Layout.fillWidth: true }
        PollingInput {
            controller: networkSettings.controller
            moduleKey: "network"
            from: 2000
            to: 60000
            stepSize: 1000
        }
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Enter one host to run a one-time check. WHAT keeps the latest result until you disable the module or close the app."
    }

    RowLayout {
        enabled: networkSettings.status.networkEnabled && !networkSettings.status.networkBusy
        InputField {
            id: target
            objectName: "networkTarget"
            Layout.fillWidth: true
            placeholderText: "Host name or IP address"
            Accessible.name: placeholderText
            maximumLength: 253
            onAccepted: networkSettings.runCheck(false)
            onTextEdited: networkSettings.error = ""
        }
        ActionButton {
            objectName: "networkResolve"
            text: "Resolve"
            enabled: !!target.text.trim()
            onClicked: networkSettings.runCheck(false)
        }
        ActionButton {
            objectName: "networkPing"
            text: "Ping"
            ToolTip.text: "Send one IPv4 or IPv6 echo request."
            enabled: !!target.text.trim()
            onClicked: networkSettings.runCheck(true)
        }
    }

    function runCheck(ping) {
        error = controller.checkNetwork(target.text.trim(), ping) ? "" : "Enter a single host name or IP address and try again.";
    }

    HintLabel {
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.WrapAnywhere
        textFormat: Text.PlainText
        text: networkSettings.status.networkBusy ? "Checking…" : networkSettings.error || networkSettings.status.networkResult
    }
}
