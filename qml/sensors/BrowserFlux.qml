pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: panel

    required property var controller
    required property var row
    readonly property var status: controller.info
    readonly property bool allowed: status.fluxExtended && status.fluxLocalControl
    readonly property bool ready: allowed && status.fluxControlsAvailable
    property bool waiting: false
    property string result: ""
    property bool succeeded: false
    spacing: Theme.spaceXs

    onReadyChanged: {
        waiting = false;
        result = "";
    }

    HintLabel {
        objectName: "fluxAccessHelp"
        Layout.fillWidth: true
        visible: !panel.row.localOnly
        wrapMode: Text.WordWrap
        text: qsTr("Local and Cloud show permissions set in Modules → f.lux → Extended Controls. Each Home Assistant installation also needs “Allow Controls From This Installation”.")
    }

    BrowserButton {
        objectName: "fluxBrowser_" + panel.row.operation
        text: panel.row.name
        enabled: panel.ready && !panel.status.fluxControlBusy && !panel.waiting
        onClicked: {
            panel.result = "";
            panel.waiting = true;
            panel.controller.requestFluxControl(panel.row.operation);
        }
    }

    HintLabel {
        objectName: "fluxBrowserFeedback"
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: !panel.ready || (panel.result && !panel.succeeded) ? Theme.warning : Theme.muted
        text: {
            if (!panel.allowed)
                return qsTr("Enable Allow Control from WHAT in Modules → f.lux → Extended Controls.");
            if (!panel.ready)
                return panel.status.fluxControlsStatus;
            if (panel.waiting)
                return qsTr("Sending request…");
            if (panel.result)
                return panel.result;
            if (panel.row.operation === "warmer" || panel.row.operation === "cooler")
                return qsTr("Changes the active saved colour temperature. Use f.lux Settings to choose an exact value.");
            if (panel.row.operation === "toggle_darkroom")
                return qsTr("f.lux may ask you to confirm Darkroom mode.");
            return panel.row.localOnly ? qsTr("Opens f.lux on this PC only.") : "";
        }
        visible: text.length > 0
    }

    Connections {
        target: panel.controller
        function onFluxControlResult(ok, message) {
            if (!panel.waiting)
                return;
            panel.waiting = false;
            panel.succeeded = ok;
            panel.result = message;
        }
    }
}
