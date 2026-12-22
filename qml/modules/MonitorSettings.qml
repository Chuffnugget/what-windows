pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import WHAT.Desktop as Desktop
import "../controls"

ColumnLayout {
    id: settings
    required property var controller
    readonly property var displays: controller.displays
    readonly property bool active: displays.enabled === true && displays.ddc_enabled === true
    // Keep delegates alive while values change during a drag.
    readonly property string identities: active
        ? JSON.stringify((displays.monitors ?? []).filter(row => row.enabled).map(row => row.id)) : "[]"
    spacing: Theme.spaceM

    OptionCheckBox {
        objectName: "enableDdc"
        Layout.fillWidth: true
        enabled: settings.displays.enabled === true
        checked: settings.displays.ddc_enabled === true
        text: qsTr("Enable DDC/CI monitor controls")
        onClicked: settings.controller.setDdcEnabled(checked)
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: !settings.displays.enabled
            ? qsTr("Turn on Displays to adjust your monitors.")
            : qsTr("Turn on DDC/CI in your monitor menu. WHAT checks each monitor for brightness, contrast and input controls. You can also adjust them in Sensors and on WHAT Desktop.")
    }

    Repeater {
        model: JSON.parse(settings.identities)
        delegate: Desktop.MonitorControls {
            required property string modelData
            objectName: "monitorSettings_" + modelData
            Layout.fillWidth: true
            Layout.maximumWidth: 620
            Layout.alignment: Qt.AlignLeft
            displayState: settings.displays
            monitorId: modelData
            showName: true
            showStatus: false
            onRequested: args => settings.controller.localDisplayCommand(args)
        }
    }

    RowLayout {
        visible: settings.active
        Layout.fillWidth: true
        ActionButton {
            objectName: "rescanDdc"
            text: qsTr("Rescan monitors")
            enabled: settings.active && !settings.displays.busy && !settings.displays.ddc_busy
            onClicked: settings.controller.refreshDisplays()
        }
        HintLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: settings.displays.ddc_status || ""
        }
    }

    PermissionOption {
        objectName: "allowDdc"
        text: qsTr("Allow Home Assistant to control monitors")
        description: qsTr("Paired homes with control access can change brightness, contrast and input. Switching input can hide this PC until you switch back on the monitor.")
        visible: settings.active
        checked: settings.displays.ddc_control_enabled === true
        onToggled: allowed => settings.controller.setDdcControl(allowed)
    }
    PermissionOption {
        objectName: "allowDdcCloud"
        text: qsTr("Allow monitor control over cloud connections")
        help: qsTr("Allow remote monitor changes through cloud connections as well as local ones.")
        visible: settings.active
        enabled: settings.displays.ddc_control_enabled === true
        checked: settings.displays.ddc_cloud === true
        badgeText: qsTr("Cloud Home Assistant")
        access: PermissionBadge.Cloud
        onToggled: allowed => settings.controller.setDdcCloud(allowed)
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.separator
    }
}
