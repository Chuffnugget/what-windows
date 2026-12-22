pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: modules
    required property var controller
    required property var features
    signal action(string name)
    spacing: 0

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

    ColumnLayout {
        visible: modules.features.includes("update_restart")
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
        model: modules.features.filter(key => !!modules.editors[key])
        delegate: Loader {
            id: editor
            required property string modelData
            objectName: "wizardEditor_" + modelData
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: item ? item.implicitHeight : 0
            Component.onCompleted: {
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
