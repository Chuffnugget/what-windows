pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../modules/ModuleStatus.js" as Status
import "WizardGuide.js" as Guide

ColumnLayout {
    id: page
    objectName: "wizardRecommendations"
    required property var controller
    required property var features
    signal configure(string key)
    spacing: Theme.spaceL

    readonly property var enabledKeys: features.filter(key => key !== "update_restart" && Status.enabled(controller, key))
    readonly property bool restartOnly: !features.includes("windows") && features.includes("update_restart")
        && controller.info.windowsEnabled && controller.info.sources.update_restart
    readonly property var groups: restartOnly ? enabledKeys.concat(["windows"]) : enabledKeys

    function reviewKey(row) {
        return [row.id, row.scope, !!row.selected, row.label, row.unit, row.group, row.kind]
    }

    Component.onCompleted: controller.refreshWizardSuggestions()
    // New sources may start reporting after the user arrives. Coalesce
    // notifications and stop all work when this step is closed.
    Timer {
        id: refresh
        interval: 2500
        onTriggered: if (page.visible) page.controller.refreshWizardSuggestions()
    }
    Connections {
        target: page.controller
        function onSensorsChanged() {
            if (page.visible && !refresh.running) refresh.start()
        }
    }
    onVisibleChanged: if (visible) controller.refreshWizardSuggestions()

    HintLabel {
        Layout.fillWidth: true
        color: Theme.ink
        wrapMode: Text.WordWrap
        text: qsTr("Start with a few useful readings from each enabled module. Changes save immediately. You can add more or change sharing in Sensors at any time.")
    }
    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Each row shows its saved sharing scope. Cloud sharing also depends on module permissions. Your other sensor choices stay as they are.")
    }

    HintLabel {
        visible: !page.groups.length
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("No sensor sources are enabled for this setup. You can go back to Modules or finish without sharing readings.")
    }
    Repeater {
        model: page.groups
        delegate: ColumnLayout {
            id: group
            required property string modelData
            readonly property var readings: (page.controller.wizardSuggestions[modelData] || [])
                .filter(r => !page.restartOnly || modelData !== "windows" || r.id === "win_opt_windows_updates_reboot")
            readonly property var remaining: readings.filter(row => !row.selected).map(row => row.id)
            readonly property bool displayOnly: ["haweb", "desktop", "wallpaper"].includes(modelData)
            Layout.fillWidth: true
            spacing: Theme.spaceXs
            RowLayout {
                Layout.fillWidth: true
                HintLabel {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    color: Theme.ink
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                    text: Guide.label(group.modelData)
                    wrapMode: Text.WordWrap
                }
                HintLabel {
                    visible: group.readings.length > 0
                    text: qsTr("%1 of %2 shared").arg(group.readings.length - group.remaining.length).arg(group.readings.length)
                }
                QuietButton {
                    objectName: "wizardShare_" + group.modelData
                    Accessible.name: qsTr("Share suggested readings for %1").arg(Guide.label(group.modelData))
                    property string pressedChoice: ""
                    readonly property string choice: JSON.stringify(group.readings.filter(r => !r.selected)
                        .map(r => page.reviewKey(r)))
                    visible: group.remaining.length > 0
                    text: qsTr("Share suggested")
                    onPressed: pressedChoice = choice
                    onCanceled: pressedChoice = ""
                    onClicked: {
                        if (pressedChoice === choice) page.controller.shareWizardSuggestions(group.remaining, true)
                        pressedChoice = ""
                    }
                }
                QuietButton {
                    visible: !group.readings.length && !group.displayOnly
                    text: qsTr("Settings")
                    Accessible.name: qsTr("Settings for %1").arg(Guide.label(group.modelData))
                    onClicked: page.configure(page.restartOnly && group.modelData === "windows" ? "update_restart" : group.modelData)
                }
            }
            HintLabel {
                Layout.fillWidth: true
                visible: !group.readings.length
                text: !group.displayOnly && page.controller.wizardReading ? qsTr("Looking for readings…") : Guide.waiting(group.modelData)
                wrapMode: Text.WordWrap
            }
            Repeater {
                model: group.readings.length
                delegate: RowLayout {
                    id: reading
                    required property int index
                    readonly property var dataRow: group.readings[index] || ({})
                    readonly property string label: (dataRow.label || "") + (dataRow.unit ? "  ·  " + dataRow.unit : "")
                    // Separate groups may have identically named sensors, e.g. OBS
                    // streaming and recording both have an “Active” reading.
                    readonly property string fullLabel: [label, dataRow.group].filter(Boolean).join(" · ")
                    Layout.fillWidth: true
                    spacing: Theme.spaceM
                    OptionCheckBox {
                        objectName: "wizardShareSensor_" + reading.dataRow.id
                        // A scan can replace a suggestion in this slot between press and release.
                        readonly property string choice: JSON.stringify(page.reviewKey(reading.dataRow))
                        property string pressedChoice: ""
                        onPressed: pressedChoice = choice
                        onCanceled: pressedChoice = ""
                        nextCheckState: () => (pressedChoice === choice ? !reading.dataRow.selected : reading.dataRow.selected)
                            ? Qt.Checked : Qt.Unchecked
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 260
                        clip: true
                        text: page.width < 590 ? reading.fullLabel : reading.label
                        checked: !!reading.dataRow.selected
                        Accessible.name: Guide.label(group.modelData) + " · " + reading.fullLabel
                        Accessible.description: scopeLabel.text
                        ToolTip.text: reading.fullLabel
                        onClicked: {
                            if (pressedChoice === choice) page.controller.shareWizardSuggestions([reading.dataRow.id], checked)
                            pressedChoice = ""
                        }
                    }
                    HintLabel {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 220
                        visible: page.width >= 590
                        text: reading.dataRow.group || ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    HintLabel {
                        id: scopeLabel
                        color: reading.dataRow.selected ? Theme.accent : Theme.muted
                        text: (!reading.dataRow.available ? qsTr("Offline  ·  ") : "")
                            + ([qsTr("Off"), qsTr("LAN"), qsTr("Cloud"), qsTr("LAN + cloud")][reading.dataRow.scope || 0] || "")
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
        }
    }
}
