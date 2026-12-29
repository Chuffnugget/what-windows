import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: settings

    // Let the section narrow below the two-column grid's minimum so it can wrap again.
    Layout.minimumWidth: 0

    required property var controller
    required property var status
    signal notification(string message)

    readonly property var choices: [
        {key: "balanced", label: qsTr("Balanced")},
        {key: "efficient", label: qsTr("Efficient")},
        {key: "realtime", label: qsTr("Real-time")},
        {key: "custom", label: qsTr("Custom")}
    ]
    // Keep the draft independent of unrelated status updates from the PC.
    readonly property string appliedPreset: status.publishingPreset || "custom"
    readonly property int appliedNormal: status.publishingNormalMs
    readonly property int appliedFast: status.publishingHighMs
    readonly property string selectedPreset: choices[preset.currentIndex]?.key || "custom"
    readonly property bool custom: selectedPreset === "custom"
    readonly property bool automatic: selectedPreset === "balanced" || selectedPreset === "efficient"
    readonly property var rates: controller.publishingPresetInfo(selectedPreset)
    readonly property bool modified: selectedPreset !== appliedPreset
        || (custom && (normal.value !== appliedNormal || fast.value !== appliedFast))

    spacing: Theme.spaceS

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Choose how often this PC sends changed readings to all Home Assistant installations. Local widgets and icons keep their own refresh rates.")
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceS

        ChoiceBox {
            id: preset
            objectName: "publishingPreset"
            Accessible.name: qsTr("Publishing preset")
            Layout.fillWidth: true
            Layout.maximumWidth: 320
            Layout.minimumWidth: 0
            model: settings.choices
            textRole: "label"
            valueRole: "key"
            currentIndex: settings.choices.findIndex(choice => choice.key === settings.appliedPreset)
        }

        ActionButton {
            objectName: "applyPublishingPreset"
            text: settings.modified ? qsTr("Apply") : qsTr("Applied")
            enabled: settings.modified
            primary: enabled
            ToolTip.text: qsTr("Save this preset for all homes. Sensor overrides are kept.")
            onClicked: {
                const saved = settings.controller.setPublishingPreset(settings.selectedPreset, normal.value, fast.value);
                settings.notification(saved ? qsTr("Sensor updates saved.") : qsTr("Check the publishing intervals and try again."));
            }
        }
    }

    HintLabel {
        Layout.fillWidth: true
        color: Theme.secondary
        wrapMode: Text.WordWrap
        text: {
            switch (settings.selectedPreset) {
            case "balanced":
                return qsTr("Recommended for everyday use. Filters small changes and sends detailed hardware readings less often.");
            case "efficient":
                return qsTr("For busy installations. Longer intervals and minimum changes reduce history volume.");
            case "realtime":
                return qsTr("For live dashboards. Sends small changes too, which can add a lot of history.");
            default:
                return qsTr("Set your own intervals. Minimum changes apply only to sensors you customise.");
            }
        }
    }

    GridLayout {
        visible: settings.custom
        // The fixed-size inputs keep the grid as narrow as one column when stacked.
        readonly property real singleRowWidth: normalColumn.implicitWidth + fastColumn.implicitWidth + columnSpacing
        columns: settings.width >= Math.max(360, singleRowWidth) ? 2 : 1
        columnSpacing: Theme.spaceM
        rowSpacing: Theme.spaceS

        ColumnLayout {
            id: normalColumn
            spacing: Theme.spaceXs
            HintLabel { text: qsTr("Normal interval") }
            NumberInput {
                id: normal
                objectName: "publishingNormalMs"
                Accessible.name: qsTr("Normal interval in milliseconds")
                Layout.preferredWidth: 168
                unit: "ms"
                from: 100
                to: 60000
                value: settings.appliedNormal
                ToolTip.text: qsTr("Minimum time between ordinary numeric updates, from 100 to 60,000 ms.")
            }
        }

        ColumnLayout {
            id: fastColumn
            spacing: Theme.spaceXs
            HintLabel { text: qsTr("Fast interval") }
            NumberInput {
                id: fast
                objectName: "publishingHighMs"
                Accessible.name: qsTr("Fast interval in milliseconds")
                Layout.preferredWidth: 168
                unit: "ms"
                from: 50
                to: normal.value
                value: settings.appliedFast
                ToolTip.text: qsTr("For sensors marked Fast, from 50 ms up to the normal interval.")
            }
        }
    }

    HintLabel {
        Layout.fillWidth: true
        visible: !settings.custom
        color: Theme.accent
        wrapMode: Text.WordWrap
        text: visible ? qsTr("Normal %1 s   ·   Fast %2 s").arg(settings.rates.normalMs / 1000).arg(settings.rates.highMs / 1000) : ""
    }

    HintLabel {
        Layout.fillWidth: true
        visible: settings.automatic
        wrapMode: Text.WordWrap
        text: visible ? qsTr("Per core %1 s   ·   Memory %2 s   ·   Storage capacity %3 s\nSmaller changes wait up to %4 s.")
            .arg(settings.rates.coreMs / 1000).arg(settings.rates.memoryMs / 1000)
            .arg(settings.rates.storageMs / 1000).arg(settings.rates.maxWaitMs / 1000) : ""
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("In Sensors, tick Fast for quicker updates or expand a numeric reading to set its interval and minimum change. Events and availability changes go through immediately.")
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Want live readings without saving their history? In Home Assistant, use Developer Tools → Actions → WHAT → Generate Recorder exclusions to prepare optional YAML.")
    }
}
