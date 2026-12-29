import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../components"

DragScrollView {
    id: settingsScroll

    // The port stays a draft across focus changes and connection tests.
    // Changing the live listener can disconnect every paired home.
    function applyPort() {
        if (!ready || !connectionDirty || !validPort) return;
        lanTest.reset();
        controller.saveApiPort(Number(port.text));
        savedPort = controller.configuredPort();
        // Leave a rejected port in the field for correction or another test.
        if (Number(port.text) === savedPort) port.text = String(savedPort);
    }

    Connections {
        target: settingsScroll.controller
        function onApiPortChangeFailed(rejectedPort, message) {
            // A late bind failure must not overwrite a newer edit or its test.
            if (Number(port.text) !== rejectedPort) return;
            settingsScroll.savedPort = settingsScroll.controller.configuredPort();
            lanTest.reset();
            lanTest.notice = message;
        }
    }

    function flushHeartbeat() {
        if (!heartbeatSave.running) return;
        heartbeatSave.stop();
        controller.saveHeartbeat(publishing.value);
    }

    Timer {
        id: heartbeatSave

        interval: 500
        onTriggered: controller.saveHeartbeat(publishing.value)
    }

    Component.onCompleted: {
        publishing.value = status.publishSeconds;
        savedPort = controller.configuredPort();
        port.text = String(savedPort);
        Qt.callLater(function () {
            settingsScroll.ready = true;
        });
    }

    function openSection(name) {
        settingsSearch.text = "";
        const sections = {
            portable: portableSection,
            connection: connectionSection,
            localDelivery: localDeliverySection,
            startup: startupSection,
            updates: updatesSection
        };
        const section = sections[name];
        if (!section)
            return;
        if (section === localDeliverySection) connectionSection.expanded = true;
        section.expanded = true;
        Qt.callLater(section.reveal);
    }

    required property var controller
    readonly property var status: controller.info
    property bool portable: status.packaged !== true
    readonly property bool mqttActive: status.running && (status.connectionTls || "").indexOf("MQTT") >= 0
    readonly property bool apiActive: status.running
        && (status.connectionTls || "").split(" + ").some(part => part.indexOf("TLS") === 0)
    readonly property bool transportConnected: apiActive || mqttActive
    property Item backdropSource: null
    required property var updater
    property string configurationMessage: ""
    property bool ready: false
    property int savedPort: 0
    readonly property bool connectionDirty: port.text !== String(savedPort)
    readonly property bool validPort: port.acceptableInput && /^[0-9]{4,5}$/.test(port.text)
    // A late listener failure can restore the previous port after a save.
    onStatusChanged: {
        if (!ready || savedPort === status.configuredPort) return;
        const keepDraft = connectionDirty;
        savedPort = controller.configuredPort();
        if (!keepDraft) port.text = String(savedPort);
    }
    signal notification(string message)
    signal entityCleanupRequested(string homeId, string homeName)
    signal timingRequested
    signal installUpdateRequested
    signal releaseBrowserRequested
    signal rotateTokenRequested
    signal renewCertificateRequested
    objectName: "settingsScroll"
    clip: true
    contentWidth: availableWidth
    contentHeight: settingsContents.implicitHeight
    topPadding: settingsToolbar.implicitHeight + Theme.spaceM

    property Item toolbar: ColumnLayout {
        id: settingsToolbar
        parent: settingsScroll
        width: settingsScroll.width - Theme.scrollGutter
        spacing: Theme.spaceM
        InputField {
            id: settingsSearch

            objectName: "settingsSearch"
            Accessible.name: qsTr("Search settings")
            Layout.fillWidth: true
            placeholderText: "Search settings - pairing, MQTT, startup, theme, animations…"
            rightPadding: 42
            onTextChanged: settingsScroll.contentItem.contentY = 0

            QuietButton {
                ToolTip.text: "Clear the current search."
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: Theme.toolTipDelay
                ToolTip.timeout: Theme.toolTipTimeout
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: "×"
                visible: settingsSearch.text.length > 0
                onClicked: settingsSearch.clear()
                Accessible.name: "Clear settings search"
            }
        }

        RowLayout {
            ActionButton {
                ToolTip.text: "Open the Home Assistant API and MQTT connection settings."
                objectName: "mqttSettingsShortcut"
                text: "Connection Settings"
                onClicked: settingsScroll.openSection("connection")
            }

            ActionButton {
                ToolTip.text: "Open update settings to check GitHub, review versions or choose a release."
                text: "Application Updates"
                onClicked: settingsScroll.openSection("updates")
            }

            Item {
                Layout.fillWidth: true
            }
        }

    }

    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ScrollBar.vertical: WideScrollBar {
        parent: settingsScroll
        x: settingsScroll.width - width
        y: settingsScroll.topPadding
        height: settingsScroll.availableHeight
    }

    ColumnLayout {
        id: settingsContents

        width: settingsScroll.availableWidth - Theme.scrollGutter
        spacing: Theme.spaceM

        HintLabel {
            objectName: "settingsNoResults"
            text: "No matching settings"
            visible: settingsSearch.text.trim().length > 0
                && ![entityCleanupSection, portableSection, connectionSection, backupSection,
                    startupSection, appearanceSection, updatesSection, securitySection]
                    .some(section => section.searchMatch)
            Layout.fillWidth: true
        }

        SettingsSection {
            id: entityCleanupSection

            query: settingsSearch.text
            title: "Home Assistant Entities"
            keywords: "cleanup clear unavailable stale unshared obsolete remove entities"
            detail: "Clear stale, unshared or obsolete entities"

            HintLabel {
                text: "Preview obsolete entities before removing them from Home Assistant. Selected sensors are kept even when unavailable. Requires the updated integration and a local-sharing connection."
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }

            ChoiceBox {
                id: cleanupInstallation
                objectName: "cleanupInstallation"
                model: controller.installationConfiguration
                textRole: "displayName"
                valueRole: "id"
                Layout.fillWidth: true
                ToolTip.text: "Only this installation's entity registry will be inspected or cleaned. It must have an authenticated Local connection."
            }

            ActionButton {
                ToolTip.text: "Ask Home Assistant for a cleanup preview. You review the proposed removals before confirming; selected but unavailable sensors are kept."
                objectName: "previewEntityCleanup"
                text: "Clear Stale or Unshared Entities…"

                enabled: !!cleanupInstallation.currentValue && controller.entityCleanup.busy !== true
                onClicked: settingsScroll.entityCleanupRequested(cleanupInstallation.currentValue, cleanupInstallation.currentText)
            }
        }

        SettingsSection {
            id: portableSection

            query: settingsSearch.text
            objectName: "portableSection"
            keywords: "executable location path folder exe"
            title: settingsScroll.portable ? "Portable Mode" : "Installation"
            detail: settingsScroll.portable ? "Limitations and installer" : "Installed and managed by Windows"

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceM

                HintLabel {
                    text: "Executable Location"
                    Layout.fillWidth: true
                }

                TextArea {
                    objectName: "installationExecutablePath"
                    text: controller.executablePath
                    Layout.fillWidth: true
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    textFormat: TextEdit.PlainText
                    color: Theme.ink
                    padding: 0
                    background: Item {}
                    ToolTip.text: "The full path of this running copy of WHAT. Select the text to copy it."
                }

                HintLabel {
                    text: settingsScroll.portable
                        ? "You are running WHAT without Windows package identity (portable or a development build). Install WHAT using Setup.exe for all supported features."
                        : "You are running the installed version of WHAT. Installation-dependent features are available, subject to Windows permissions and compatible hardware."
                    color: settingsScroll.portable ? Theme.warning : Theme.muted
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                HintLabel {
                    visible: settingsScroll.portable
                    text: "Notification collection: portable WHAT cannot read Windows notification counts, application, time, title or contents. Sending notifications from Home Assistant to this PC still works."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                HintLabel {
                    visible: settingsScroll.portable
                    text: "Windows Dynamic Lighting: background RGB control and Windows lighting priority registration require installation. This restriction does not apply to separate RGB modules such as iCUE."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                HintLabel {
                    visible: settingsScroll.portable
                    text: "Updates: portable WHAT can check for releases automatically, but cannot install updates in place. Download and extract a new portable ZIP manually, or install WHAT for in-app MSIX updates."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                HintLabel {
                    visible: settingsScroll.portable
                    text: "Normal sensors, BEACN, Home Assistant API and MQTT remain available in portable mode. Setup.exe installs the signed MSIX and requests approval for certificate trust when needed. Quit the portable copy, install using Setup.exe, then launch WHAT from Start."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                ActionButton {
                    ToolTip.text: "Open the GitHub releases page to download the installer for this PC."
                    visible: settingsScroll.portable
                    text: "Get WHAT Installer…"
                    onClicked: updater.openReleases()
                }
            }
        }

        SettingsSection {
            id: connectionSection

            query: settingsSearch.text
            title: "Home Assistant Installations"
            keywords: "default home desktop widgets api mqtt broker host port username password tls ssl certificate remote cloud nabu casa fallback heartbeat local sharing start stop restart "
                + [localDeliverySection, deliverySection].map(section =>
                    [section.title, section.detail, section.keywords].join(" ")).join(" ")
            detail: "Named API and MQTT connections, pairing and sensor delivery"
            expanded: true

            ServiceControls {
                controller: settingsScroll.controller
                transportConnected: settingsScroll.transportConnected
                onNotification: message => settingsScroll.notification(message)
            }

            HintLabel {
                text: "Start and Stop control sharing for all installations. Sensors continue collecting while sharing is stopped."
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }

            InstallationList {
                controller: settingsScroll.controller
                backdropSource: settingsScroll.backdropSource
                onNotification: message => settingsScroll.notification(message)
            }

            SettingsSection {
                id: localDeliverySection
                title: "Local Pairing and Delivery"
                detail: "Shared listening port and connection heartbeat"
                query: settingsSearch.text
                keywords: "api websocket local port heartbeat test LAN connection"
                HintLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: "Direct connections use this port, with a separate token for each installation. Copy the matching installation's pairing details above."
                }
                GridLayout {
                    // Fixed-width children cap the grid at its current row width.
                    // Use the section's available space to decide when to unwrap.
                    readonly property real singleRowWidth: portCaption.implicitWidth + port.implicitWidth
                        + heartbeatCaption.implicitWidth + publishing.implicitWidth + 3 * columnSpacing
                    columns: parent && parent.width >= singleRowWidth ? 4 : 2
                    columnSpacing: Theme.spaceS
                    rowSpacing: Theme.spaceS
                    HintLabel { id: portCaption; text: "Listening Port" }
                    InputField {
                        id: port
                        objectName: "portInput"
                        Accessible.name: qsTr("Listening port")
                        implicitWidth: 130
                        maximumLength: 5
                        validator: IntValidator { bottom: 1024; top: 65535; locale: "C" }
                        ToolTip.text: qsTr("Test a port without changing sharing. Choose Apply port to switch the listener.")
                    }
                    HintLabel { id: heartbeatCaption; text: "Heartbeat" }
                    NumberInput {
                        id: publishing
                        objectName: "heartbeatInput"
                        Accessible.name: qsTr("Heartbeat in seconds")
                        from: 1
                        to: 300
                        unit: "s"
                        onValueModified: heartbeatSave.restart()
                        ToolTip.text: "How often WHAT sends a keepalive update to Home Assistant, even when readings have not changed. This does not control the Overview ECG. The ECG marks replies to separate checks sent every 5 seconds, confirming the Home Assistant integration is responding. Sensor sampling and Normal/Fast publishing use their own intervals."
                    }
                }
                ConnectionTest {
                    id: lanTest
                    objectName: "settingsLanTest"
                    Layout.fillWidth: true
                    controller: settingsScroll.controller
                    route: "lan"
                    configuration: ({port: settingsScroll.validPort ? Number(port.text) : 0})
                }
                HintLabel {
                    visible: settingsScroll.connectionDirty
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: settingsScroll.validPort
                        ? qsTr("Saved port is %1. Applying a new port restarts active sharing. Update the port in Home Assistant too.").arg(settingsScroll.savedPort)
                        : qsTr("Enter a port between 1024 and 65535. Saved port is %1.").arg(settingsScroll.savedPort)
                }
                RowLayout {
                    visible: settingsScroll.connectionDirty
                    ActionButton {
                        objectName: "applyApiPort"
                        text: qsTr("Apply port")
                        enabled: settingsScroll.validPort && !lanTest.pending
                        onClicked: settingsScroll.applyPort()
                    }
                    QuietButton {
                        objectName: "resetApiPort"
                        text: qsTr("Undo")
                        onClicked: port.text = String(settingsScroll.savedPort)
                    }
                }
                HintLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: "This heartbeat sends keepalive updates. The Overview ECG uses separate response checks every 5 seconds, so changing this interval does not change its beat frequency."
                }
            }

            SettingsSection {
                id: deliverySection

                query: settingsSearch.text
                title: qsTr("Sensor Updates")
                keywords: "publish publishing interval rate fast normal milliseconds frequency preset efficient balanced real-time realtime custom threshold minimum change maximum wait recorder history exclude"
                detail: qsTr("Publishing presets and update intervals for Home Assistant")

                SensorPublishingSettings {
                    Layout.fillWidth: true
                    controller: settingsScroll.controller
                    status: settingsScroll.status
                    onNotification: message => settingsScroll.notification(message)
                }
            }
        }

        SettingsSection {
            id: backupSection
            objectName: "configurationBackupSection"

            query: settingsSearch.text
            title: "Configuration Backup"
            keywords: "yaml export import restore settings preferences pending cancel"
            detail: controller.configurationImportPending ? "Pending import on next start" : "Export or restore your preferences"

            ColumnLayout {
                id: configurationContents

                Layout.fillWidth: true
                spacing: Theme.spaceM

                HintLabel {
                    text: "Keep your YAML backup private. It includes addresses, usernames, sensor names and Desktop layouts with any pasted dashboard URLs, text and action parameters. Saved connection passwords, pairing keys and linked documents stay on this PC."
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                RowLayout {
                    ActionButton {
                        ToolTip.text: "Save an unencrypted configuration backup. Review dashboard content before sharing."
                        objectName: "exportConfiguration"
                        enabled: !controller.configurationBusy
                        text: "Export Configuration…"
                        onClicked: controller.exportConfiguration()
                    }

                    ActionButton {
                        ToolTip.text: "Choose a backup and review its contents before scheduling an import for the next start."
                        objectName: "importConfiguration"
                        enabled: !controller.configurationBusy
                        text: "Import Configuration…"
                        onClicked: controller.previewConfiguration()
                    }
                }

                HintLabel {
                    text: settingsScroll.configurationMessage
                    visible: text.length > 0
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                ActionButton {
                    objectName: "cancelConfigurationImport"
                    visible: controller.configurationImportPending === true
                    enabled: !controller.configurationBusy
                    text: "Cancel Pending Import"
                    ToolTip.text: "Remove the queued copy. Your current settings and the backup you chose stay unchanged."
                    onClicked: controller.cancelConfigurationImport()
                }
            }
        }

        SettingsSection {
            id: startupSection

            query: settingsSearch.text
            title: "Startup"
            keywords: "windows sign in login minimised minimized notification tray launch"
            detail: "Windows sign-in and system tray behaviour"

            ColumnLayout {
                id: startupContents

                Layout.fillWidth: true
                spacing: Theme.spaceM

                OptionCheckBox {
                    id: startup
                    objectName: "windowsStartupSetting"

                    ToolTip.text: settingsScroll.status.isolatedProfile
                        ? "Windows startup is unavailable when using a separate data directory."
                        : settingsScroll.status.startupAvailable
                        ? "Launch WHAT automatically when you sign in to Windows."
                        : "Windows startup is disabled in Debug builds. Use a Release build."
                    checked: settingsScroll.status.startup
                    nextCheckState: () => checkState
                    onClicked: controller.setStartupEnabled(!checked)
                    text: "Start at Windows Sign-In"
                    enabled: settingsScroll.status.startupAvailable
                        && !settingsScroll.status.testMode && !settingsScroll.status.startupBusy
                }

                HintLabel {
                    visible: !settingsScroll.status.startupAvailable
                    text: settingsScroll.status.isolatedProfile
                        ? "This profile uses a separate data directory. Windows sign-in settings are unchanged."
                        : "Windows startup is disabled in Debug builds. Use an installed or portable Release build."
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                OptionCheckBox {
                    ToolTip.text: "Start WHAT in the system tray instead of opening the main window."
                    objectName: "startMinimisedSetting"
                    text: "Start Minimised"
                    checked: settingsScroll.status.startMinimised
                    onClicked: controller.setStartMinimised(checked)
                }

                Label {
                    textFormat: Text.PlainText
                    text: "Run in the system tray when WHAT opens."
                    color: Theme.muted
                    font.pixelSize: Theme.fontCaption
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                OptionCheckBox {
                    ToolTip.text: "Show a Windows notification confirming that WHAT started in the system tray."
                    objectName: "startupNotificationSetting"
                    text: "Show a Startup Notification When Minimised"
                    checked: settingsScroll.status.startupNotice
                    enabled: settingsScroll.status.startMinimised
                    onClicked: controller.setStartupNotice(checked)
                }
            }
        }

        SettingsSection {
            id: appearanceSection

            query: settingsSearch.text
            title: "Appearance"
            keywords: "theme colour color blue grey gray dark animation animate motion hover logo timing minimise minimize maximise maximize window"
            detail: "Theme, animations and interface timing"

            ColumnLayout {
                id: appearanceContents

                Layout.fillWidth: true
                spacing: Theme.spaceM

                RowLayout {
                    Label {
                        textFormat: Text.PlainText
                        text: "Theme"
                        color: Theme.ink
                    }

                    ChoiceBox {
                        objectName: "themeSelector"
                        Accessible.name: "Application theme"
                        textRole: "label"
                        valueRole: "name"
                        model: Theme.choices
                        currentIndex: Math.max(0, Theme.choices.findIndex(theme => theme.name === controller.uiTheme))
                        onActivated: controller.uiTheme = currentValue
                        ToolTip.text: "Change the colours throughout WHAT. Your choice is applied immediately and remembered on this PC."
                    }
                }

                OptionCheckBox {
                    ToolTip.text: "Animate WHAT pages, menus, controls, panels and the logo. Turn this off to make their state changes immediate."
                    objectName: "animationsToggle"
                    text: "Enable Animations"
                    checked: Theme.animationsEnabled
                    onClicked: controller.setAnimationsEnabled(checked)
                }

                HintLabel {
                    text: "Page transitions, menus, logos, hover effects and expanding sections. Helper text, prompts and the main window have no open or close animation. Changes apply immediately and are remembered."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                OptionCheckBox {
                    ToolTip.text: "Let Windows animate minimising and restoring the WHAT window."
                    objectName: "windowAnimationsToggle"
                    text: "Use Windows Window Animations"
                    checked: settingsScroll.status.windowAnimationsEnabled !== false
                    enabled: Theme.animationsEnabled
                    onClicked: controller.setWindowAnimationsEnabled(checked)
                }

                ActionButton {
                    ToolTip.text: "Adjust menu, page, control, panel, logo and notification timings."
                    text: "Animation Timings…"
                    onClicked: settingsScroll.timingRequested()
                }
            }
        }

        SettingsSection {
            id: updatesSection

            query: settingsSearch.text
            objectName: "updatesSection"
            title: "Application Updates"
            keywords: "version github beta release download install automatic certificate signing expired signature"
            detail: (updater.info.signingWarning || {}).title || "Release channel and update preferences"

            ColumnLayout {
                id: updateSettings
                readonly property var signingWarning: updater.info.signingWarning || ({})

                Layout.fillWidth: true
                spacing: Theme.spaceM

                WarningBanner {
                    objectName: "updateSigningWarning"
                    visible: !!updateSettings.signingWarning.title
                    title: updateSettings.signingWarning.title || ""
                    detail: updateSettings.signingWarning.detail || ""
                    critical: updateSettings.signingWarning.critical === true
                    actionText: "Open GitHub Releases"
                    inlineAction: true
                    actionHelp: "Open WHAT's official releases. Download Setup.exe for your PC and run it over the existing installation to keep your settings."
                    onActionTriggered: updater.openReleases(updateSettings.signingWarning.version || "")
                }

                HintLabel {
                    text: "Running version: " + updater.info.current
                    Layout.fillWidth: true
                }

                HintLabel {
                    visible: settingsScroll.portable
                    text: "Portable mode: update checks work, but update installation requires the installed version of WHAT."
                    color: Theme.warning
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                ActionButton {
                    ToolTip.text: "Review features that require installation and open the installer download page."
                    visible: settingsScroll.portable
                    text: "Portable Limitations and Installer…"
                    onClicked: settingsScroll.openSection("portable")
                }

                OptionCheckBox {
                    ToolTip.text: "Check for releases asynchronously at startup and every four hours. WHAT still asks before installing an update."
                    text: "Check GitHub for Updates Automatically"
                    checked: updater.info.automatic
                    onClicked: updater.setAutomatic(checked)
                }

                OptionCheckBox {
                    ToolTip.text: "Include beta and other prerelease builds when checking for updates."
                    objectName: "betaUpdatesToggle"
                    text: "Include Beta Updates"
                    checked: updater.info.betaUpdates
                    enabled: !updater.info.busy
                    onClicked: updater.setBetaUpdates(checked)
                }

                HintLabel {
                    text: updater.info.status
                    color: updater.info.error ? Theme.error : Theme.muted
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                HintLabel {
                    visible: !updater.info.canInstall && (!!updater.info.available || !updater.info.packaged)
                    text: updater.info.installBlockedReason
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                ProgressBar {
                    palette.dark: Theme.brand
                    palette.midlight: Theme.outline
                    objectName: "updateDownloadProgress"
                    visible: updater.info.busy
                    Layout.fillWidth: true
                    from: 0
                    to: 1
                    value: updater.info.progress
                    indeterminate: !updater.info.downloading || updater.info.downloadTotal <= 0
                }

                HintLabel {
                    visible: updater.info.busy && updater.info.downloading
                    text: (updater.info.downloadBytes / 1048576).toFixed(1) + " MB"
                            + (updater.info.downloadTotal > 0
                                ? " / " + (updater.info.downloadTotal / 1048576).toFixed(1)
                                    + " MB · " + Math.floor(updater.info.progress * 100) + "%"
                                : " downloaded")
                }

                RowLayout {
                    ActionButton {
                        ToolTip.text: "Check GitHub for an update on your selected release channel."
                        text: "Check Now"
                        enabled: !updater.info.busy
                        onClicked: updater.check()
                    }

                    ActionButton {
                        ToolTip.text: "Review the offered update, then download and run its installer. WHAT closes for installation."
                        objectName: "installUpdateButton"
                        text: "Download and Install…"
                        primary: true
                        enabled: !settingsScroll.portable && updater.info.canInstall
                        onClicked: settingsScroll.installUpdateRequested()
                    }

                    ActionButton {
                        ToolTip.text: "Browse available releases, including older versions, and review one before installing it."
                        text: "Choose Release…"
                        enabled: !updater.info.busy
                        onClicked: settingsScroll.releaseBrowserRequested()
                    }

                    ActionButton {
                        ToolTip.text: "Open WHAT releases on GitHub to read release notes and download files."
                        text: "Open Releases"
                        onClicked: updater.openReleases()
                    }
                }

                HintLabel {
                    text: "Automatic checks never install anything. Choose a release to upgrade or return to an older version. Beta releases are hidden unless enabled."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
            }
        }

        HintLabel {
            text: settingsScroll.status.settingsStatus
            visible: text.length > 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.accent
        }

        SettingsSection {
            id: securitySection

            query: settingsSearch.text
            title: "Pairing and Security"
            keywords: "token pairing replace reset renew certificate fingerprint expires expiry tls security manage restart logging home assistant"
            detail: "Pairing token and connection certificate"

            ColumnLayout {
                id: certificateSettings

                Layout.fillWidth: true
                spacing: Theme.spaceM

                RowLayout {
                    Layout.fillWidth: true
                    ToggleSwitch {
                        id: appControlPermission
                        objectName: "appControlPermission"
                        checkedColor: Theme.warning
                        Layout.fillWidth: true
                        text: "Allow Home Assistant to Manage WHAT"
                        checked: settingsScroll.status.appControlEnabled
                        ToolTip.text: "Allow paired Home Assistant connections to change diagnostic logging and the normal publishing interval, and restart WHAT. This does not grant Windows power controls or memory dumps."
                        onToggled: controller.setAppControlEnabled(checked)
                    }
                    PermissionBadge {
                        text: appControlPermission.checked ? "Home Assistant Can Run" : "Not Allowed"
                        access: appControlPermission.checked ? PermissionBadge.Controls : PermissionBadge.Blocked
                        help: appControlPermission.ToolTip.text
                    }
                }

                HintLabel {
                    text: "Adds app controls to the WHAT PC device in Home Assistant. Version, uptime and process diagnostics are available without this permission."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                HintLabel {
                    text: settingsScroll.status.certificateWarning
                        || (settingsScroll.status.certificateExpiry
                            ? "Expires: " + settingsScroll.status.certificateExpiry
                                + " (" + settingsScroll.status.certificateDays + " days remaining)"
                            : "Preparing certificate…")
                    color: settingsScroll.status.certificateExpired ? Theme.error
                        : settingsScroll.status.certificateWarning ? Theme.warning : Theme.muted
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                HintLabel {
                    text: "Renewal changes the fingerprint. It does not change your token, PC identity or sensor selections."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                ActionButton {
                    ToolTip.text: "Generate a separate new token for every installation after confirmation. Reconfigure each Home Assistant installation using its own new Pairing details."
                    text: "Replace All Pairing Tokens…"
                    onClicked: settingsScroll.rotateTokenRequested()
                }

                ActionButton {
                    ToolTip.text: "Generate a new TLS certificate after confirmation. Home Assistant will need its new fingerprint."
                    text: settingsScroll.status.certificateBusy ? "Generating certificate…" : "Renew certificate…"
                    enabled: !settingsScroll.status.certificateBusy
                    onClicked: settingsScroll.renewCertificateRequested()
                }
            }
        }
    }
}
