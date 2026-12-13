pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ModuleCard {
    id: card

    moduleKey: "flux"
    heading: "f.lux"
    summary: qsTr("Lighting readings and optional desktop controls")
    keywords: [heading, summary, portSection.title, portSection.detail, portSection.keywords, heartbeat.text,
               "flux colour color temperature kelvin relative brightness smart lights hue huect unit fade unitfade lan api post copy url heartbeat",
               extendedSection.title, extendedSection.detail, extendedSection.keywords].join(" ")
    readonly property var status: controller.info
    readonly property int configuredPort: status.fluxPort
    readonly property bool portEdited: port.text !== String(configuredPort)
    readonly property bool validPort: /^[1-9][0-9]{3,4}$/.test(port.text) && Number(port.text) >= 1024 && Number(port.text) <= 65535
    readonly property bool extended: status.fluxExtended === true
    readonly property bool localAllowed: extended && status.fluxLocalControl === true
    readonly property bool haAllowed: extended && status.fluxHaControl === true
    readonly property var controlActions: [
        { operation: "dimmer", label: qsTr("Dimmer") },
        { operation: "brighter", label: qsTr("Brighter") },
        { operation: "warmer", label: qsTr("Warmer") },
        { operation: "cooler", label: qsTr("Cooler") },
        { operation: "toggle_disable", label: qsTr("Pause 1 Hour / Resume") },
        { operation: "toggle_darkroom", label: qsTr("Toggle Darkroom") },
        { operation: "toggle_grayscale", label: qsTr("Toggle Grayscale") },
        { operation: "open_settings", label: qsTr("Open f.lux Settings") }
    ]
    property string portError: ""
    property string lastResult: ""
    property bool lastResultOk: false
    onLocalAllowedChanged: lastResult = ""
    onModuleOnChanged: if (!moduleOn) lastResult = ""

    Connections {
        target: card.controller
        function onFluxControlResult(ok, message) {
            if (card.moduleOn && card.localAllowed) {
                card.lastResultOk = ok;
                card.lastResult = message || (ok ? qsTr("Request sent to f.lux.") : qsTr("Could not send the request."));
            }
        }
    }

    HintLabel {
        objectName: "fluxStatus"
        Layout.fillWidth: true
        visible: card.moduleOn && !card.status.fluxFeedIssue
        wrapMode: Text.WordWrap
        text: card.status.fluxStatus
        color: card.status.fluxConnected ? Theme.accent : Theme.muted
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("In f.lux, open Options and Smart Lighting → Connected Lighting. Paste this address into “Post to this URL when f.lux changes”.")
    }

    RowLayout {
        Layout.fillWidth: true
        visible: !!address.text

        InputField {
            id: address
            objectName: "fluxUrl"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            readOnly: true
            text: card.status.fluxUrl
            Accessible.name: qsTr("Local f.lux URL")
            onTextChanged: copyFeedback.stop()
        }

        ActionButton {
            objectName: "fluxCopyUrl"
            Layout.preferredWidth: 106
            enabled: card.status.fluxListening && !!address.text
            text: copyFeedback.running && enabled ? qsTr("Copied") : qsTr("Copy URL")
            ToolTip.text: qsTr("Copy the address for f.lux on this PC.")
            onClicked: {
                if (card.controller.copyFluxUrl())
                    copyFeedback.restart();
                else {
                    address.forceActiveFocus();
                    address.selectAll();
                }
            }
            Timer { id: copyFeedback; interval: 1800 }
        }
    }

    ModuleSection {
        id: portSection
        objectName: "fluxPortSection"
        title: qsTr("Advanced Connection Settings")
        detail: qsTr("Change the local port used by the f.lux address")
        keywords: [applyPort.text, retryPort.text, "listener socket port conflict bind"].join(" ")
        query: card.query
        searchContext: "f.lux flux"
        showToggle: false
        readonly property bool needsPort: card.moduleOn && card.status.fluxListening === false
        onNeedsPortChanged: if (needsPort) expanded = true

        RowLayout {
            enabled: portSection.contentExpanded
            HintLabel { text: qsTr("Local Port") }

            InputField {
                id: port
                objectName: "fluxPort"
                implicitWidth: 100
                maximumLength: 5
                text: String(card.configuredPort)
                validator: RegularExpressionValidator { regularExpression: /[1-9][0-9]{0,4}/ }
                Accessible.name: qsTr("f.lux listening port")
                ToolTip.text: qsTr("Choose an unused port between 1024 and 65535 on this PC.")
                onTextChanged: card.portError = ""
                onAccepted: if (applyPort.enabled) applyPort.click()
            }

            ActionButton {
                id: applyPort
                objectName: "fluxApplyPort"
                text: qsTr("Apply Port")
                enabled: card.portEdited && card.validPort
                onClicked: card.portError = card.controller.setFluxPort(Number(port.text))
            }

            ActionButton {
                id: retryPort
                objectName: "fluxRetry"
                visible: card.status.fluxCanRetry === true
                enabled: !card.portEdited
                text: qsTr("Retry")
                ToolTip.text: qsTr("Try listening again on the saved port.")
                onClicked: card.controller.retryFlux()
            }
        }

        HintLabel {
            objectName: "fluxPortHint"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: card.portError || (card.validPort ? qsTr("After changing the port, copy the new URL into f.lux.")
                                 : qsTr("Enter a port from 1024 to 65535."))
            color: card.validPort && !card.portError ? Theme.muted : Theme.warning
        }
    }

    OptionCheckBox {
        id: heartbeat
        objectName: "fluxHeartbeat"
        text: qsTr("Expect Updates Every Minute")
        checked: card.status.fluxHeartbeat
        onClicked: card.controller.setFluxHeartbeat(checked)
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("By default f.lux sends changes only. If you enable one-minute updates in f.lux, tick this box to mark readings unavailable after three missed updates.")
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Some versions also send Hue colour temperature in kelvin and Unit fade. WHAT shows Unit fade as the raw value from 0 to 1 because f.lux has not documented its exact meaning.")
    }

    ModuleSection {
        id: extendedSection
        objectName: "fluxExtendedSection"
        title: qsTr("Extended Controls (Experimental)")
        detail: qsTr("Adjust f.lux on this PC or from a paired Home Assistant installation")
        searchContext: "f.lux flux"
        keywords: [qsTr("Saved targets"), "day evening bedtime brightness temperature colour color schedule permissions disable greyscale",
                   localPermission.text, localPermission.badgeText, haPermission.text, cloudPermission.text, refreshControls.text,
                   card.controlActions.map(action => action.label).join(" ")].join(" ")
        query: card.query
        active: card.extended
        onToggled: allowed => card.controller.setFluxExtended(allowed)

        HintLabel {
            visible: !extendedSection.active
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("Enable Extended Controls to see saved colour targets and choose who can operate f.lux.")
        }

        RowLayout {
            visible: extendedSection.active
            Layout.fillWidth: true
            HintLabel {
                objectName: "fluxControlsStatus"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                wrapMode: Text.WordWrap
                text: card.status.fluxControlsStatus || qsTr("Checking f.lux…")
                color: card.status.fluxControlsAvailable ? Theme.muted : Theme.warning
            }
            ActionButton {
                id: refreshControls
                objectName: "fluxRefreshControls"
                compact: true
                text: qsTr("Refresh")
                Accessible.name: qsTr("Refresh f.lux compatibility and saved targets")
                onClicked: card.controller.refreshFluxControls()
            }
        }

        HintLabel {
            objectName: "fluxSavedTargets"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            readonly property var targets: card.status.fluxSchedule || ({})
            visible: extendedSection.active && text.length > 0
            text: {
                const entries = [];
                if (Number.isInteger(targets.outdoor))
                    entries.push(qsTr("Day %1 K").arg(targets.outdoor));
                if (Number.isInteger(targets.indoor))
                    entries.push(qsTr("Evening %1 K").arg(targets.indoor));
                if (Number.isInteger(targets.late))
                    entries.push(qsTr("Bedtime %1 K").arg(targets.late));
                return entries.length ? qsTr("Saved targets — %1").arg(entries.join(" · ")) : "";
            }
        }

        PermissionOption {
            id: localPermission
            objectName: "fluxLocalControl"
            visible: extendedSection.active
            text: qsTr("Allow Control from WHAT")
            badgeText: qsTr("Local Control")
            help: qsTr("Allow the buttons below to change f.lux in your Windows session.")
            checked: card.status.fluxLocalControl === true
            onToggled: allowed => card.controller.setFluxLocalControl(allowed)
        }
        PermissionOption {
            id: haPermission
            objectName: "fluxHaControl"
            visible: extendedSection.active
            text: qsTr("Allow Home Assistant Control")
            help: qsTr("Allow paired Home Assistant installations to send f.lux actions to this PC.")
            checked: card.status.fluxHaControl === true
            onToggled: allowed => card.controller.setFluxHaControl(allowed)
        }
        PermissionOption {
            id: cloudPermission
            objectName: "fluxCloudControl"
            visible: card.haAllowed
            text: qsTr("Allow Control over Cloud Connections")
            help: qsTr("Also accept f.lux actions from Home Assistant connections using the cloud sharing scope.")
            badgeText: qsTr("Cloud Home Assistant")
            access: PermissionBadge.Cloud
            checked: card.status.fluxCloudControl === true
            onToggled: allowed => card.controller.setFluxCloudControl(allowed)
        }

        HintLabel {
            Layout.fillWidth: true
            visible: card.localAllowed || card.haAllowed
            wrapMode: Text.WordWrap
            text: qsTr("Warmer and Cooler change the active saved schedule target. Darkroom may ask for confirmation in f.lux.")
        }

        Flow {
            visible: card.localAllowed
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: Theme.spaceS
            Repeater {
                model: card.controlActions
                delegate: ActionButton {
                    required property var modelData
                    objectName: "fluxControl_" + modelData.operation
                    text: modelData.label
                    ToolTip.text: modelData.operation === "open_settings"
                        ? qsTr("Open the f.lux window on this PC to edit exact colours and presets.") : ""
                    enabled: card.localAllowed && card.status.fluxControlsAvailable === true
                             && !card.status.fluxControlBusy
                    onClicked: {
                        card.lastResult = "";
                        card.controller.requestFluxControl(modelData.operation);
                    }
                }
            }
        }
        HintLabel {
            objectName: "fluxControlFeedback"
            visible: card.localAllowed && text.length > 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: card.status.fluxControlBusy || card.lastResultOk ? Theme.muted : Theme.warning
            text: card.status.fluxControlBusy ? qsTr("Sending request…") : card.lastResult
            Accessible.role: Accessible.StaticText
        }
    }
}
