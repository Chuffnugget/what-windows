pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: review
    objectName: "wizardReview"
    required property var controller
    required property bool dirty
    signal requested(int index, string homeId)
    signal pcSettingsRequested(string section)
    spacing: Theme.spaceM

    // A switch can finish or roll back while Review is open. Ignore heartbeats,
    // message counts and other telemetry that don't change the displayed route.
    property var sections: []
    readonly property string transportKey: JSON.stringify(controller.installations.map(home =>
        [home.id, home.connected, home.state?.activeType, home.state?.switching, home.state?.switchError]))
    onTransportKeyChanged: if (sections.length) Qt.callLater(snapshot)
    Connections {
        target: review.controller
        function onInstallationConfigurationChanged() { Qt.callLater(review.snapshot) }
        function onWizardSuggestionsChanged() { Qt.callLater(review.snapshot) }
        // The tray can stop or start sharing without changing any home's client count.
        function onLanEndpointChanged() { Qt.callLater(review.snapshot) }
    }
    function label(key) {
        const names = {obs: "OBS Studio", hwinfo: "HWiNFO", haweb: "Home Assistant Web",
            flux: "f.lux", coretemp: "Core Temp", wallpaper: "Wallpaper Engine",
            nvidia: "NVIDIA", icue: "iCUE", beacn: "BEACN", wifi: "Wi-Fi",
            custom: "Custom sensors", network: "Network tools", update_restart: "Windows Update restart status"}
        return names[key] || key.charAt(0).toUpperCase() + key.slice(1).replace(/_/g, " ")
    }
    function switches(map) {
        return Object.keys(map).sort().map(key => [label(key), map[key]])
    }
    function snapshot() {
        const info = controller.wizardReviewInfo()
        const desktop = controller.desktop
        const screen = desktop.monitors.find(row => row.id === desktop.monitor)
        const groups = []
        const service = [[qsTr("Sharing"), info.running ? qsTr("Running") : qsTr("Stopped")], [qsTr("Start WHAT with Windows"), info.startup],
                         [qsTr("Selected readings"), String(info.selected)],
                         [qsTr("WHAT API port"), String(info.configuredPort)],
                         [qsTr("Sensor sampling"), info.sampleSeconds + " s"],
                         [qsTr("Heartbeat"), info.publishSeconds + " s"]]
        groups.push({title: qsTr("This PC"), rows: service, actions: [
            {key: "connection", label: qsTr("Sharing")},
            {key: "localDelivery", label: qsTr("Port and heartbeat")},
            {key: "startup", label: qsTr("Startup")},
            {key: "sensors", label: qsTr("Select readings")},
            {key: "modules", label: qsTr("Module intervals")}
        ]})
        for (const home of info.homes) {
            // The retained connection supplies the client count until the new
            // protocol has been verified. A saved preference alone is not live.
            const state = home.state || {}
            const active = home.enabled && (home.connected || state.switching) && state.activeType
            const pending = active && active !== home.type && !state.switchError
            const mqtt = (active || home.type) === "mqtt"
            const broker = home.mqtt || {}
            const rows = [[qsTr("Connection"), home.enabled !== false],
                          [qsTr("Protocol"), mqtt ? "MQTT" : "WHAT API"],
                          [qsTr("Allow controls"), home.controls !== false],
                          [qsTr("Current status"), home.connected ? qsTr("Connected") : qsTr("Offline")],
                          [qsTr("Direct LAN"), !mqtt && home.allowLan !== false],
                          [qsTr("Cloud / Nabu Casa"), !mqtt && !!home.url]]
            if (!mqtt && home.url) rows.push([qsTr("Cloud address"), home.url])
            if (mqtt) rows.push([qsTr("Broker"), broker.host + " · " + broker.port],
                [qsTr("Broker location"), broker.scope === "local" ? qsTr("LAN") : qsTr("Cloud")],
                [qsTr("TLS encryption"), !!broker.tls], [qsTr("Username"), !!broker.username],
                [qsTr("Saved password"), !!home.hasPassword], [qsTr("Custom CA"), !!broker.ca],
                [qsTr("Client certificate"), !!broker.certificate])
            if (pending)
                rows.push([qsTr("Checking connection"), home.type === "mqtt" ? "MQTT" : "WHAT API"])
            else if (home.enabled && state.switchError)
                rows.push([qsTr("Connection change"), state.switchError])
            groups.push({title: home.displayName + (home.id === controller.defaultInstallationId ? qsTr(" · Default") : ""),
                         step: 0, homeId: home.id, rows: rows})
        }
        groups.push({title: "WHAT Desktop", step: 2, rows: [
            [qsTr("Desktop"), desktop.enabled], [qsTr("Open at startup"), desktop.openOnStart],
            [qsTr("Normal window"), desktop.windowed], [qsTr("Display"), screen?.label || qsTr("Default display")],
            [qsTr("Keyboard shortcut"), desktop.hotkey || qsTr("None")]]})
        const modules = []
        for (const key of controller.wizardState.available) {
            if (key === "desktop" || key === "update_restart") continue
            modules.push([label(key), key === "haweb" ? controller.homeAssistantWeb.enabled : controller.moduleEnabled(key)])
        }
        groups.push({title: qsTr("Modules"), step: 3, rows: modules})
        const sensors = [[qsTr("Selected readings in enabled modules"), String(info.selected)]]
        for (const key of controller.wizardState.available) {
            const suggestions = controller.wizardSuggestions[key] || []
            if (suggestions.length && controller.moduleEnabled(key))
                sensors.push([label(key), qsTr("%1 of %2 suggested").arg(suggestions.filter(s => s.selected).length).arg(suggestions.length)])
        }
        groups.push({title: qsTr("Sensors"), step: 4, rows: sensors})
        groups.push({title: qsTr("Windows readings"), step: 3, rows: switches(info.sources).filter(row => row[0] !== "HWiNFO")})
        groups.push({title: qsTr("Control permissions"), step: 3, rows: switches(info.controlPermissions)})
        const options = []
        const available = controller.wizardState.available
        function add(key, rows) {
            if (available.includes(key)) options.push(...rows)
        }
        add("obs", [[qsTr("OBS WebSocket port"), String(info.obsPort)], [qsTr("OBS saved password"), !!info.obsHasPassword]])
        add("haweb", [[qsTr("Web dashboard configured"), !!controller.homeAssistantWeb.url],
                      [qsTr("Web display mode"), controller.homeAssistantWeb.mode],
                      [qsTr("Web scale"), controller.homeAssistantWeb.scale + "%"]])
        add("windows", [[qsTr("Displays"), !!controller.displays.enabled],
                        [qsTr("DDC/CI brightness"), !!controller.displays.ddc_enabled],
                        [qsTr("Display controls"), !!controller.displays.control_enabled],
                        [qsTr("Dynamic Lighting"), !!controller.dynamicLighting.enabled],
                        [qsTr("Lighting controls"), !!controller.dynamicLighting.control_enabled],
                        [qsTr("Cloud lighting controls"), !!controller.dynamicLighting.cloud]])
        add("icue", [[qsTr("iCUE direct"), !!info.icueDirectEnabled], [qsTr("iCUE controls"), !!info.icueControl],
                     [qsTr("iCUE automation"), !!info.icueAutomationEnabled],
                     [qsTr("iCUE automation controls"), !!info.icueAutomationControl]])
        add("flux", [[qsTr("f.lux port"), String(info.fluxPort)], [qsTr("f.lux heartbeat"), !!info.fluxHeartbeat],
                     [qsTr("f.lux local controls"), !!info.fluxLocalControl], [qsTr("f.lux HA controls"), !!info.fluxHaControl],
                     [qsTr("f.lux cloud controls"), !!info.fluxCloudControl]])
        for (const key of ["beacn", "voicemeeter", "wallpaper"]) {
            if (!available.includes(key)) continue
            const moduleSettings = controller[key]
            options.push([qsTr("%1 controls").arg(label(key)), !!moduleSettings.control_enabled],
                         [qsTr("%1 cloud controls").arg(label(key)), !!moduleSettings.cloud])
        }
        add("wallpaper", [[qsTr("Share wallpaper path"), !!controller.wallpaper.share_path]])
        add("custom", [[qsTr("Custom sensors over cloud"), !!controller.customSources.cloudEnabled]])
        groups.push({title: qsTr("Module settings"), step: 3, rows: options})
        sections = groups
    }
    Component.onCompleted: {
        snapshot()
        controller.refreshWizardSuggestions()
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: review.dirty ? Theme.warning : Theme.muted
        text: review.dirty ? qsTr("This review shows saved settings. Finish will take you to your unsaved edits.")
            : qsTr("Check your saved choices before finishing. Connections can be offline. Options under a disabled module take effect when you enable it.")
    }
    Repeater {
        // Preserve the section and its scroll/focus position across a refresh.
        model: review.sections.length
        delegate: Rectangle {
            id: section
            required property int index
            readonly property var modelData: review.sections[index]
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            implicitHeight: content.implicitHeight + 2 * Theme.spaceM
            color: Theme.surface
            border.color: Theme.outline
            radius: 10
            ColumnLayout {
                id: content
                x: Theme.spaceM
                y: Theme.spaceM
                width: Math.max(1, parent.width - 2 * x)
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        color: Theme.ink
                        font.pixelSize: Theme.fontHeading
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                        text: section.modelData.title
                        wrapMode: Text.Wrap
                    }
                    QuietButton {
                        visible: !section.modelData.actions
                        text: qsTr("Edit")
                        Accessible.name: qsTr("Edit %1").arg(section.modelData.title)
                        onClicked: review.requested(section.modelData.step, section.modelData.homeId || "")
                    }
                }
                Flow {
                    visible: !!section.modelData.actions
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Theme.spaceS
                    Repeater {
                        model: section.modelData.actions || []
                        delegate: ActionButton {
                            required property var modelData
                            objectName: "wizardReview_" + modelData.key
                            text: modelData.label
                            compact: true
                            onClicked: {
                                if (modelData.key === "modules") review.requested(3, "")
                                else review.pcSettingsRequested(modelData.key)
                            }
                        }
                    }
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: width >= 650 ? 2 : 1
                    columnSpacing: Theme.spaceXl
                    rowSpacing: Theme.spaceS
                    Repeater {
                        model: section.modelData.rows
                        delegate: Item {
                            id: entry
                            required property var modelData
                            readonly property var value: modelData[1]
                            readonly property bool flag: typeof value === "boolean"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.minimumWidth: 0
                            implicitHeight: Math.max(option.implicitHeight, choice.implicitHeight)
                            HintLabel {
                                id: option
                                width: Math.max(1, entry.width - choice.width - Theme.spaceS)
                                anchors.verticalCenter: parent.verticalCenter
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                text: entry.modelData[0]
                            }
                            Label {
                                id: choice
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.right: parent.right
                                width: Math.min(implicitWidth, Math.max(90, entry.width * 0.62))
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                horizontalAlignment: Text.AlignRight
                                font.weight: Font.DemiBold
                                padding: 5
                                color: !entry.flag ? Theme.ink : entry.value ? Theme.accent : Theme.muted
                                text: !entry.flag ? String(entry.value) : entry.value ? qsTr("Enabled") : qsTr("Disabled")
                                background: Rectangle {
                                    visible: entry.flag
                                    color: Qt.alpha(entry.value ? Theme.accent : Theme.muted, 0.10)
                                    radius: 6
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
