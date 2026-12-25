pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../components"
import "../components/InstallationSettings.js" as InstallationSettings

ColumnLayout {
    id: connection
    required property var controller
    required property string installationId
    property string selectedId: ""
    property bool loaded: false
    property bool stale: false
    property bool localTls: true
    property string savedConfig: ""
    property string originalFields: ""
    readonly property bool dirty: loaded && (password.length > 0 || formStamp() !== originalFields)
    readonly property string brokerPassword: password.text
    property bool saving: false
    // API routing and the broker's data scope are independent. In particular,
    // switching protocols must not reclassify a saved broker.
    property int apiRoute: 0
    property int brokerRoute: -1
    property string error: ""
    readonly property bool mqtt: protocol.currentIndex === 1
    readonly property var homes: controller.installationConfiguration
    readonly property bool cloud: route.currentIndex !== 0
    readonly property int routeIndex: route.currentIndex
    readonly property bool startOnSave: controller.wizardState.firstRun && !controller.info.running && active.checked
    readonly property string routeNotice: mqtt ? "" : controller.routeChangeNotice(
        selectedId, routeIndex !== 1, cloud ? address.text : "")
    onRouteNoticeChanged: routeConsent.checked = false
    signal homeSelected(string id)
    signal reviewRequested()
    signal discardRequested()
    onDiscardRequested: restore(installationId)
    signal saved(string id)
    spacing: Theme.spaceS

    Component.onCompleted: {
        restore(installationId);
        loaded = true;
    }
    onInstallationIdChanged: if (loaded && !saving && installationId !== selectedId) syncHome()
    onHomesChanged: if (loaded && !saving) syncHome()

    function formStamp() {
        return JSON.stringify([homeName.text, protocol.currentIndex, route.currentIndex, address.text,
            active.checked, controls.checked, brokerHost.text, port.value, localTls,
            username.text, ca.text, certificate.text, key.text]);
    }

    function syncHome() {
        const id = installationId || selectedId;
        const row = homes.find(home => home.id === id);
        if (InstallationSettings.key(row || {}) !== savedConfig) {
            if (dirty) {
                stale = true;
                error = qsTr("The saved home changed while you were editing. Reload its settings before saving.");
            } else {
                restore(id);
            }
        } else if (stale) {
            // A rollback restored the original settings. Keep the draft intact.
            stale = false;
            error = "";
        }
        // ComboBox may reset its index when the model is replaced.
        Qt.callLater(syncIndex);
    }

    function syncIndex() {
        homeChoice.currentIndex = homes.findIndex(home => home.id === selectedId);
    }

    function restore(id) {
        const row = homes.find(home => home.id === id)
            || homes.find(home => home.id === controller.defaultInstallationId) || homes[0] || {};
        const broker = row.mqtt || {};
        selectedId = row.id || "";
        syncIndex();
        homeName.text = row.name || "Home Assistant";
        protocol.currentIndex = row.type === "mqtt" ? 1 : 0;
        apiRoute = !row.url ? 0 : row.allowLan === false ? 1 : 2;
        brokerRoute = broker.host || mqtt ? (broker.scope === "local" ? 0 : 1) : -1;
        route.currentIndex = mqtt ? brokerRoute : apiRoute;
        active.checked = row.enabled !== false;
        controls.checked = row.controls !== false;
        address.text = row.url || "";
        brokerHost.text = broker.host || "";
        port.value = broker.port || 8883;
        localTls = broker.tls !== false;
        username.text = broker.username || "";
        password.clear();
        ca.text = broker.ca || "";
        certificate.text = broker.certificate || "";
        key.text = broker.key || "";
        advanced.checked = !!ca.text || !!certificate.text || !!key.text;
        error = "";
        routeConsent.checked = false;
        stale = false;
        savedConfig = InstallationSettings.key(row);
        originalFields = formStamp();
        if (selectedId !== installationId) homeSelected(selectedId);
    }

    function connectionValues() {
        const previous = homes.find(home => home.id === selectedId);
        return {
            id: selectedId, name: homeName.text.trim(),
            type: mqtt ? "mqtt" : "api", enabled: active.checked, controls: controls.checked,
            allowLan: mqtt ? previous?.allowLan !== false : route.currentIndex !== 1,
            url: mqtt ? previous?.url || "" : cloud ? address.text.trim() : "",
            mqtt: mqtt ? {
                host: brokerHost.text.trim(), port: port.value, scope: cloud ? "cloud" : "local",
                tls: cloud || tls.checked, username: username.text, ca: ca.text.trim(),
                certificate: certificate.text.trim(), key: key.text.trim()
            } : previous?.mqtt || {}
        };
    }

    function save() {
        if (stale) return false;
        error = "";
        if (routeNotice && !routeConsent.checked) {
            error = "Review the connection change and confirm before saving.";
            routeConsent.forceActiveFocus();
            return false;
        }
        if (!mqtt && cloud && !address.text.trim()) {
            error = "Enter your Home Assistant HTTPS address to use the cloud.";
            address.forceActiveFocus();
            return false;
        }
        if (mqtt && route.currentIndex === 2) {
            error = "Choose one broker location, or use WHAT API for both routes.";
            return false;
        }
        const previous = homes.find(home => home.id === selectedId);
        const value = connectionValues();
        const start = startOnSave;
        // Reviewing an existing connection must not reapply the transport.
        if (previous && !controller.wizardState.firstRun && !dirty) {
            saved(selectedId);
            return true;
        }
        saving = true;
        const ok = controller.saveInstallation(value, mqtt ? password.text : "", false);
        saving = false;
        if (ok) {
            restore(selectedId);
            if (start) controller.startService();
            saved(selectedId);
        } else {
            error = controller.installationError;
        }
        return ok;
    }

    Connections {
        target: connection.controller
        enabled: connection.saving
        function onInstallationSaved(id) { connection.selectedId = id; }
    }

    ChoiceBox {
        id: homeChoice
        objectName: "wizardHome"
        visible: connection.homes.length > 1
        Layout.fillWidth: true
        textRole: "displayName"
        valueRole: "id"
        model: connection.homes
        Accessible.name: "Existing installation"
        onActivated: index => {
            const home = connection.homes[index];
            if (!home || home.id === connection.selectedId) return;
            if (connection.dirty) {
                connection.syncIndex();
                connection.reviewRequested();
                return;
            }
            connection.restore(home.id);
        }
    }

    QuietButton {
        objectName: "wizardReloadHome"
        visible: connection.stale
        text: qsTr("Reload saved settings")
        onClicked: connection.restore(connection.installationId)
    }

    HintLabel { text: "Home name" }
    InputField {
        id: homeName
        objectName: "wizardName"
        Layout.fillWidth: true
        maximumLength: 80
        Accessible.name: "Home name"
    }
    HintLabel { text: "Where should WHAT connect?" }
    ChoiceBox {
        id: route
        objectName: "wizardRoute"
        Layout.fillWidth: true
        model: ["LAN only", "Cloud only", "LAN and cloud"]
        Accessible.name: "Connection location"
        onActivated: {
            if (currentIndex === 2) protocol.currentIndex = 0;
            if (connection.mqtt) {
                connection.brokerRoute = currentIndex;
            } else {
                connection.apiRoute = currentIndex;
            }
        }
    }

    HintLabel { text: "Connection type" }
    ChoiceBox {
        id: protocol
        objectName: "wizardProtocol"
        Layout.fillWidth: true
        model: ["WHAT API  ·  Recommended", "MQTT"]
        Accessible.name: "Connection type"
        onActivated: {
            if (currentIndex === 1) {
                if (connection.brokerRoute < 0)
                    connection.brokerRoute = connection.apiRoute === 0 ? 0 : 1;
                route.currentIndex = connection.brokerRoute;
            } else {
                route.currentIndex = connection.apiRoute;
            }
        }
    }
    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: connection.mqtt ? "Use the same broker as Home Assistant. Each MQTT connection uses one location."
            : route.currentIndex === 2 ? "Use your LAN first. WHAT connects to the HTTPS address when the direct connection drops."
            : route.currentIndex === 1 ? "WHAT connects out to Home Assistant. Direct LAN pairing is disabled for this home."
            : "Home Assistant connects directly to this PC. You’ll get the pairing details next."
    }
    InputField {
        id: address
        objectName: "wizardUrl"
        visible: !connection.mqtt && connection.cloud
        Layout.fillWidth: true
        maximumLength: 2048
        placeholderText: "https://your-instance.ui.nabu.casa"
        Accessible.name: "Home Assistant HTTPS address"
    }
    HintLabel {
        visible: !connection.mqtt && !connection.cloud && !connection.routeNotice && address.text.length > 0
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.warning
        text: "Saving LAN only removes the saved cloud address for this home."
    }
    HintLabel {
        Layout.fillWidth: true
        visible: !!text
        text: connection.routeNotice
        color: Theme.warning
        wrapMode: Text.WordWrap
    }
    OptionCheckBox {
        id: routeConsent
        objectName: "wizardConfirmRoute"
        visible: !!connection.routeNotice
        text: "Switch now, even if I need to reconfigure"
    }
    ColumnLayout {
        visible: connection.mqtt
        Layout.fillWidth: true
        spacing: Theme.spaceS
        RowLayout {
            Layout.fillWidth: true
            InputField {
                id: brokerHost
                objectName: "wizardBroker"
                Layout.fillWidth: true
                Layout.minimumWidth: 100
                maximumLength: 253
                placeholderText: "Broker host"
                Accessible.name: placeholderText
            }
            NumberInput {
                id: port
                objectName: "wizardBrokerPort"
                Layout.preferredWidth: 115
                from: 1
                to: 65535
                unit: ""
                Accessible.name: "Broker port"
            }
        }
        InputField {
            id: username
            objectName: "wizardUsername"
            Layout.fillWidth: true
            placeholderText: "MQTT username"
            Accessible.name: placeholderText
        }
        InputField {
            id: password
            objectName: "wizardPassword"
            echoMode: TextInput.Password
            maximumLength: 4096
            Layout.fillWidth: true
            placeholderText: mqttTest.keepsPassword ? qsTr("Password saved · leave blank to keep it") : qsTr("MQTT password")
            Accessible.name: "MQTT password"
        }
        OptionCheckBox {
            id: tls
            objectName: "wizardTls"
            enabled: !connection.cloud
            checked: connection.cloud || connection.localTls
            onClicked: connection.localTls = checked
            text: connection.cloud ? "TLS required for cloud" : "Use TLS"
        }
        OptionCheckBox { id: advanced; text: "Show certificate settings" }
        InputField {
            id: ca
            objectName: "wizardCa"
            visible: advanced.checked
            Layout.fillWidth: true
            placeholderText: "CA certificate path"
            Accessible.name: placeholderText
        }
        InputField {
            id: certificate
            objectName: "wizardCertificate"
            visible: advanced.checked
            Layout.fillWidth: true
            placeholderText: "Client certificate path"
            Accessible.name: placeholderText
        }
        InputField {
            id: key
            objectName: "wizardKey"
            visible: advanced.checked
            Layout.fillWidth: true
            placeholderText: "Private key path"
            Accessible.name: placeholderText
        }
    }
    ConnectionTest {
        objectName: "wizardLanTest"
        Layout.fillWidth: true
        visible: !connection.mqtt && connection.routeIndex !== 1
        controller: connection.controller
        route: "lan"
        configuration: ({port: controller.info.configuredPort})
    }
    ConnectionTest {
        objectName: "wizardCloudTest"
        Layout.fillWidth: true
        visible: !connection.mqtt && connection.cloud
        controller: connection.controller
        route: "cloud"
        configuration: ({url: address.text})
    }
    ConnectionTest {
        id: mqttTest
        objectName: "wizardMqttTest"
        enabled: !connection.stale
        Layout.fillWidth: true
        visible: connection.mqtt
        controller: connection.controller
        route: "mqtt"
        configuration: connection.connectionValues()
        password: connection.brokerPassword
    }
    OptionCheckBox { id: active; objectName: "wizardEnabled"; text: "Enable this connection" }
    OptionCheckBox {
        id: controls
        objectName: "wizardControls"
        text: "Allow permitted Home Assistant commands"
        ToolTip.text: "Each command still requires its own permission in WHAT."
    }
}
