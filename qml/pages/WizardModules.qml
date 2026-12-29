pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../modules/ModuleStatus.js" as Status
import "WizardGuide.js" as Guide

ColumnLayout {
    id: modules
    required property var controller
    required property var features
    signal action(string name)
    required property string selectedHome
    signal navigated()
    spacing: Theme.spaceM

    readonly property var steps: features.filter(k => !!editors[k]
        || (k === "update_restart" && !features.includes("windows")))
    property int index: 0
    readonly property string key: steps[index] || ""
    readonly property bool last: index >= steps.length - 1
    readonly property var probe: Guide.moduleProbe(controller, key)
    readonly property bool connected: !!key && !probe.missingFeature && !!Status.enabled(controller, key)
        && !!Status.connected(controller, key)
    readonly property bool builtIn: ["windows", "desktop", "haweb", "custom", "network", "update_restart"].includes(key)
    readonly property string dashboard: {
        const homes = controller.installationConfiguration;
        const home = homes.find(h => h.id === selectedHome) || homes.find(h => h.id === controller.defaultInstallationId);
        return home?.type !== "mqtt" && /^https?:\/\/[^@?#]+$/i.test(home?.url || "") ? home.url : "";
    }
    readonly property string detection: {
        if (builtIn) return qsTr("Built into WHAT");
        if (probe.unconfigured) return qsTr("Not configured");
        if (probe.missingFeature) return qsTr("Partly connected");
        if (connected) return qsTr("Connected");
        if (controller.wizardScanning || probe.checking) return qsTr("Checking this PC…");
        if (probe.sharing) return qsTr("Shared memory detected");
        if (probe.running) return qsTr("Running");
        if (probe.installed || (key === "wallpaper" && controller.wallpaper.installed)) return qsTr("Installed");
        if (key === "obs" && probe.port) return qsTr("OBS settings found");
        return qsTr("Couldn’t confirm installation");
    }
    function showStep(i) {
        if (i < 0 || i >= steps.length) return;
        modules.forceActiveFocus();
        index = i;
        navigated();
    }
    function showDraft(editor) {
        for (let i = 0; i < cards.count; ++i)
            if (cards.itemAt(i)?.item === editor) showStep(i);
    }
    onStepsChanged: index = 0
    Component.onCompleted: controller.discoverWizardModules()

    readonly property Item draft: {
        for (let i = 0; i < cards.count; ++i) {
            const editor = cards.itemAt(i);
            if (editor?.status === Loader.Ready && editor.item?.dirty)
                return editor.item;
        }
        return null;
    }

    // Use the real module editors, including their validation, polling and
    // permission switches. An upgrade instantiates only the unreviewed ones.
    readonly property var editors: ({
        obs: "Obs", network: "Network", hwinfo: "Hwinfo", coretemp: "CoreTemp",
        haweb: "HomeAssistantWeb", windows: "Windows", wallpaper: "Wallpaper",
        voicemeeter: "Voicemeeter", beacn: "Beacn", flux: "Flux", icue: "Icue",
        custom: "Custom", nvidia: "Nvidia", desktop: "Desktop"
    })

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceM
        HintLabel {
            text: qsTr("%1 of %2").arg(modules.index + 1).arg(modules.steps.length)
            color: Theme.accent
        }
        ChoiceBox {
            objectName: "wizardModuleChoice"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            model: modules.steps.map(k => Guide.label(k))
            currentIndex: modules.index
            Accessible.name: qsTr("Choose module")
            onActivated: i => modules.showStep(i)
        }
        QuietButton {
            objectName: "wizardCheckModules"
            text: qsTr("Check again")
            enabled: !modules.controller.wizardScanning
            onClicked: modules.controller.discoverWizardModules()
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceXs
        Repeater {
            model: modules.steps.length
            delegate: Rectangle {
                required property int index
                Layout.fillWidth: true
                implicitHeight: 3
                radius: 1.5
                color: index === modules.index ? Theme.accent : Theme.outline
            }
        }
    }
    HintLabel {
        objectName: "wizardDetection"
        Layout.fillWidth: true
        text: modules.detection + (modules.probe.version ? "  ·  " + modules.probe.version : "")
        color: modules.probe.missingFeature || modules.probe.unconfigured ? Theme.warning
            : modules.builtIn || modules.connected || modules.probe.running ? Theme.accent : Theme.secondary
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        wrapMode: Text.WordWrap
    }
    HintLabel {
        objectName: "wizardModuleGuidance"
        Layout.fillWidth: true
        text: Guide.instructions(modules.key, modules.probe, modules.connected)
        color: Theme.ink
        wrapMode: Text.WordWrap
    }
    ActionButton {
        objectName: "wizardObsDetectedPort"
        enabled: Status.enabled(modules.controller, "obs")
        visible: modules.key === "obs" && !!modules.probe.port
            && modules.probe.port !== modules.controller.info.obsPort
        text: qsTr("Use detected port %1").arg(modules.probe.port || "")
        onClicked: cards.itemAt(modules.index)?.item?.useDetectedPort(modules.probe.port)
    }
    ActionButton {
        objectName: "wizardUseDashboardUrl"
        enabled: Status.enabled(modules.controller, "haweb")
        visible: modules.key === "haweb" && !!modules.dashboard && modules.dashboard !== modules.controller.homeAssistantWeb.url
        text: qsTr("Use the address from Connection")
        ToolTip.text: modules.dashboard
        onClicked: cards.itemAt(modules.index)?.item?.useDashboardUrl(modules.dashboard)
    }
    ColumnLayout {
        visible: modules.key === "update_restart"
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.spaceM
        ActionButton {
            visible: !modules.controller.info.windowsEnabled
            text: "Enable Windows module"
            onClicked: modules.controller.setModuleEnabled("windows", true)
        }
        OptionCheckBox {
            id: restart
            objectName: "wizardUpdateRestart"
            text: "Check if Windows Update needs a restart"
            checked: modules.controller.info.sources.update_restart
            onClicked: modules.controller.saveSources({update_restart: checked})
        }
        HintLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: modules.controller.info.windowsEnabled
                ? "Check once a minute without scanning for available updates. You can share the result in Sensors."
                : "Enable the Windows module to collect this reading."
        }
    }

    Repeater {
        id: cards
        model: modules.steps
        delegate: Loader {
            id: editor
            required property string modelData
            required property int index
            // Create only the current editor. Keep visited ones alive so a tab
            // change cannot destroy an unfinished port, password or hotkey.
            property bool visited: false
            readonly property bool current: index === modules.index && !!modules.editors[modelData]
            visible: current
            active: current || visited
            onLoaded: {
                visited = true;
                item.collapsed = false;
            }
            objectName: "wizardEditor_" + modelData
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: item ? item.implicitHeight : 0
            Component.onCompleted: {
                if (!modules.editors[modelData]) return;
                setSource(Qt.resolvedUrl("../modules/" + modules.editors[modelData] + "Settings.qml"),
                          {controller: modules.controller});
            }

            Connections {
                target: editor.item
                ignoreUnknownSignals: true
                function onControlsRequested() { modules.action("wallpaper"); }
                function onSetupRequested() { modules.action("hwinfo"); }
                function onPortableRequested() { modules.action("portable"); }
                function onCommandsRequested() { modules.action("commands"); }
                function onSensorsRequested() { modules.action("custom"); }
                function onClearDataRequested() { modules.action("clearWeb"); }
            }
        }
    }
}
