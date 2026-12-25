import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "InstallationSettings.js" as InstallationSettings

Dialog {
    id: editor
    objectName: "installationEditor"
    required property var controller
    property Item backdropSource: null
    property string installationId: ""
    property string savedConfig: ""
    property bool stale: false
    property bool removed: false
    property bool hasPassword: false
    readonly property bool blocksWebView: visible && modal
    property bool saving: false
    readonly property string routeNotice: typeField.currentIndex === 1 ? "" :
        controller.routeChangeNotice(installationId, localApi.checked, urlField.text)
    onRouteNoticeChanged: routeConsent.checked = false
    signal saved(string id)

    Connections {
        target: editor.controller
        enabled: editor.visible

        function onInstallationSaved(id) {
            if (editor.saving)
                editor.saved(id);
        }
        function onInstallationConfigurationChanged() {
            if (!editor.saving)
                editor.checkForChanges();
        }
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(740, parent.width - 40)
    height: Math.min(740, parent.height - 40)
    modal: true
    padding: 20
    closePolicy: Popup.CloseOnEscape
    title: installationId ? "Edit Home Assistant Installation" : "Add Home Assistant Installation"
    enter: null
    exit: null
    background: GlassSurface {}
    Overlay.modal: GlassBackdrop { sourceItem: editor.backdropSource }

    function currentHome() {
        return controller.installationConfiguration.find(row => row.id === installationId);
    }

    function checkForChanges() {
        if (!installationId)
            return;
        const row = currentHome();
        removed = !row;
        stale = removed || InstallationSettings.key(row) !== savedConfig;
    }

    function edit(row) {
        const value = row || {};
        const mqtt = value.mqtt || {};
        installationId = value.id || "";
        savedConfig = InstallationSettings.key(value);
        stale = false;
        removed = false;
        nameField.text = value.name || "";
        typeField.currentIndex = value.type === "mqtt" ? 1 : 0;
        enabledField.checked = value.enabled !== false;
        controlsField.checked = value.controls !== false;
        urlField.text = value.url || "";
        localApi.checked = value.allowLan !== false;
        hostField.text = mqtt.host || "";
        portField.value = mqtt.port || 8883;
        tlsField.checked = mqtt.tls !== false;
        localField.checked = mqtt.scope === "local";
        userField.text = mqtt.username || "";
        passwordField.text = "";
        clearPasswordBox.checked = false;
        hasPassword = value.hasPassword === true;
        caField.text = mqtt.ca || "";
        certificateField.text = mqtt.certificate || "";
        keyField.text = mqtt.key || "";
        errorText.text = "";
        routeConsent.checked = false;
        if (!visible)
            open();
    }

    function connectionValues() {
        return {
            id: installationId,
            name: nameField.text,
            type: typeField.currentIndex === 1 ? "mqtt" : "api",
            enabled: enabledField.checked,
            controls: controlsField.checked,
            url: urlField.text,
            allowLan: localApi.checked,
            mqtt: {
                host: hostField.text.trim(), port: portField.value,
                tls: tlsField.checked, scope: localField.checked ? "local" : "cloud",
                username: userField.text, ca: caField.text,
                certificate: certificateField.text, key: keyField.text
            }
        };
    }

    function save() {
        checkForChanges();
        if (stale)
            return;
        if (routeNotice && !routeConsent.checked) {
            errorText.text = "Review the connection change and confirm before saving.";
            routeConsent.forceActiveFocus();
            return;
        }
        const value = connectionValues();
        // Ignore saves from other editors or connection recovery callbacks.
        saving = true;
        const succeeded = controller.saveInstallation(value, passwordField.text, clearPasswordBox.checked);
        saving = false;
        if (succeeded)
            close();
        else
            errorText.text = controller.installationError;
    }

    header: Label {
        textFormat: Text.PlainText
        text: editor.title
        padding: 20
        color: Theme.ink
        font.pixelSize: Theme.fontHeading
        wrapMode: Text.WordWrap
    }

    contentItem: DragScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical: WideScrollBar {
            x: scroll.width - width
            y: scroll.topPadding
            height: scroll.availableHeight
        }
        ColumnLayout {
            width: scroll.availableWidth - 18
            spacing: Theme.spaceM
            HintLabel { text: "Installation Name" }
            InputField {
                id: nameField
                objectName: "installationName"
                Layout.fillWidth: true
                maximumLength: 80
                placeholderText: "For example: Main House"
                ToolTip.text: "A name used in WHAT to identify this Home Assistant installation. Renaming it does not change entity IDs."
            }
            RowLayout {
                Layout.fillWidth: true
                HintLabel { text: "Active Connection" }
                ChoiceBox {
                    id: typeField
                    objectName: "installationType"
                    Layout.fillWidth: true
                    model: ["Home Assistant API (Recommended)", "MQTT"]
                    ToolTip.text: "Choose the connection that carries readings and commands. Both configurations are saved. WHAT checks the new connection before switching and keeps the current connection if the check fails."
                }
                OptionCheckBox {
                    id: enabledField
                    objectName: "installationEnabled"
                    text: "Enabled"
                    ToolTip.text: "Connect this installation and accept its paired connections. Disabling it preserves its settings."
                }
            }
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: typeField.currentIndex === 0
                    ? "Recommended for most users. Connect to Home Assistant without an MQTT broker."
                    : "Use an existing MQTT broker, including one shared with Zigbee2MQTT. Connecting other services requires a compatible bridge for WHAT's protocol."
            }
            OptionCheckBox {
                id: controlsField
                text: "Allow Controls From This Installation"
                ToolTip.text: "Allow this Home Assistant installation to use controls already permitted in WHAT. Module and Local/Cloud restrictions still apply. Turn off for readings only."
            }
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: editor.installationId
                    ? "Editing keeps this installation's pairing token, PC identity and entity IDs. Use Replace Token in Pair This PC if you need a new token."
                    : "Add a separate Home Assistant server here. To update an existing pairing, cancel and select that installation in Pair This PC instead."
            }
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Use one entry per Home Assistant installation. Configure both connections below, then choose which one is active. MQTT must already be set up in Home Assistant."
            }
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.warning
                readonly property string address: urlField.text.trim().toLowerCase().replace(/\/$/, "")
                visible: address.length > 0 && controller.installationConfiguration.some(row =>
                    row.id !== editor.installationId && (row.url || "").trim().toLowerCase().replace(/\/$/, "") === address)
                text: "Another installation already uses this Home Assistant address. Edit that entry if it is the same server."
            }
            ColumnLayout {
                Layout.fillWidth: true
                Label {
                    textFormat: Text.PlainText
                    text: "Home Assistant API" + (typeField.currentIndex === 0 ? " - Selected" : " - Inactive")
                    color: Theme.ink
                    font.weight: Font.DemiBold
                }
                OptionCheckBox {
                    id: localApi
                    objectName: "installationAllowLan"
                    text: "Allow direct LAN connections"
                    checked: true
                    ToolTip.text: "Turn this off for cloud-only WHAT API access. Your HTTPS address is then required."
                }
                ConnectionTest {
                    objectName: "installationLanTest"
                    Layout.fillWidth: true
                    visible: localApi.checked
                    controller: editor.controller
                    route: "lan"
                    configuration: ({port: controller.info.configuredPort})
                }
                HintLabel { text: localApi.checked ? "Home Assistant HTTPS Address (Optional)" : "Home Assistant HTTPS Address" }
                InputField {
                    id: urlField
                    objectName: "installationUrl"
                    Layout.fillWidth: true
                    maximumLength: 2048
                    placeholderText: "https://your-instance.ui.nabu.casa"
                    ToolTip.text: "Leave blank for Home Assistant to connect directly to this PC. Set an HTTPS address for WHAT to connect when this installation's direct connection is unavailable."
                }
                ConnectionTest {
                    objectName: "installationCloudTest"
                    Layout.fillWidth: true
                    controller: editor.controller
                    route: "cloud"
                    configuration: ({url: urlField.text})
                }
                HintLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: "After saving, copy this installation's pairing details. In Home Assistant, choose WHAT API. Enter the PC address and port for local access, or leave the PC address blank for remote access using the HTTPS address above."
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceM
                Label {
                    textFormat: Text.PlainText
                    text: "MQTT" + (typeField.currentIndex === 1 ? " - Selected" : hostField.text.trim() ? " - Configured, Inactive" : " - Not Configured")
                    color: Theme.ink
                    font.weight: Font.DemiBold
                }
                HintLabel { text: "MQTT Broker" }
                RowLayout {
                    InputField {
                        id: hostField
                        objectName: "installationMqttHost"
                        Layout.fillWidth: true
                        placeholderText: "Broker hostname"
                        ToolTip.text: "The broker used by this Home Assistant installation. Enter a hostname or IP address without a scheme or topic. Zigbee2MQTT is another client of the broker; it is not the broker itself."
                    }
                    NumberInput {
                        id: portField
                        unit: ""
                        from: 1
                        to: 65535
                        ToolTip.text: "Your MQTT broker port, commonly 8883 for TLS."
                    }
                }
                OptionCheckBox {
                    id: tlsField
                    text: "Use TLS and Verify the Broker Certificate"
                    ToolTip.text: "Required for Cloud sharing. WHAT verifies the broker's certificate and hostname."
                }
                OptionCheckBox {
                    id: localField
                    text: "Use Local Sharing Permissions"
                    ToolTip.text: "Use the Local sensor selections for a broker on a trusted network. Leave off to apply Cloud selections and restrictions."
                }
                InputField {
                    id: userField
                    Layout.fillWidth: true
                    placeholderText: "Broker username (optional)"
                    ToolTip.text: "The login configured on this MQTT broker."
                }
                InputField {
                    id: passwordField
                    objectName: "installationMqttPassword"
                    enabled: !clearPasswordBox.checked
                    Layout.fillWidth: true
                    echoMode: TextInput.Password
                    placeholderText: clearPasswordBox.checked ? qsTr("Password will be removed on save")
                        : mqttTest.keepsPassword ? qsTr("Password saved · leave blank to keep it") : qsTr("Broker password (optional)")
                    ToolTip.text: "The password is protected by Windows and is never shown in the installation list or logs."
                }
                OptionCheckBox {
                    id: clearPasswordBox
                    objectName: "installationClearMqttPassword"
                    text: "Clear Saved Password"
                    visible: editor.hasPassword
                    onCheckedChanged: if (checked) passwordField.clear()
                }
                SettingsSection {
                    title: "Certificates"
                    detail: tlsField.checked ? qsTr("Optional CA and client authentication files")
                        : qsTr("Certificate paths are ignored while TLS is off")
                    InputField {
                        id: caField
                        Layout.fillWidth: true
                        placeholderText: "CA certificate path (blank uses Windows trust)"
                        ToolTip.text: "Optional CA certificate file used to verify this broker."
                    }
                    InputField {
                        id: certificateField
                        Layout.fillWidth: true
                        placeholderText: "Client certificate path"
                        ToolTip.text: "Optional client certificate if the broker requires mutual TLS."
                    }
                    InputField {
                        id: keyField
                        Layout.fillWidth: true
                        placeholderText: "Client private key path"
                        ToolTip.text: "Private key matching the client certificate. Supply both files together."
                    }
                }
                ConnectionTest {
                    id: mqttTest
                    objectName: "installationMqttTest"
                    enabled: !editor.stale
                    Layout.fillWidth: true
                    controller: editor.controller
                    route: "mqtt"
                    configuration: editor.connectionValues()
                    password: passwordField.text
                    clearPassword: clearPasswordBox.checked
                }
                HintLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: "In Home Assistant, choose MQTT when pairing WHAT. Its MQTT integration must use this same broker. A paired installation can later switch between WHAT API and MQTT without creating another entry."
                }
            }
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.warning
                visible: !!text
                text: editor.routeNotice
            }
            OptionCheckBox {
                id: routeConsent
                objectName: "installationConfirmRoute"
                visible: !!editor.routeNotice
                text: "Switch now, even if I need to reconfigure"
            }
            HintLabel {
                id: errorText
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.error
                visible: text.length > 0
            }
        }
    }
    footer: Item {
        implicitHeight: Math.max(64, buttons.implicitHeight + 32)
        RowLayout {
            id: buttons
            anchors.fill: parent
            anchors.margins: 16
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.warning
                text: !editor.stale ? "" : editor.removed
                    ? qsTr("This home was removed. Cancel and choose another home.")
                    : qsTr("This home changed. Reload to discard your draft and review the saved settings.")
            }
            QuietButton {
                objectName: "reloadInstallation"
                visible: editor.stale && !editor.removed
                text: qsTr("Reload")
                onClicked: {
                    const row = editor.currentHome();
                    if (row)
                        editor.edit(row);
                    else
                        editor.checkForChanges();
                }
            }
            QuietButton { text: "Cancel"; onClicked: editor.close() }
            ActionButton {
                objectName: "saveInstallation"
                enabled: !editor.stale
                text: "Save Installation"
                ToolTip.text: "Save this installation and apply its connection settings."
                onClicked: editor.save()
            }
        }
    }
    onClosed: passwordField.text = ""
}
