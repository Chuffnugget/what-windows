import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

RowLayout {
    id: service

    required property var controller
    required property bool transportConnected
    signal notification(string message)
    spacing: Theme.spaceS

    Rectangle {
        width: 8
        height: 8

        color: service.transportConnected ? Theme.accent : Theme.error
    }

    Label {
        textFormat: Text.PlainText
        text: controller.info.running ? "Service running" : "Service stopped"
        color: Theme.ink
        Layout.rightMargin: 10
    }

    ActionButton {
        ToolTip.text: qsTr("Start sharing with all enabled Home Assistant installations using their saved API or MQTT settings.")
        text: "Start"
        primary: !controller.info.running
        enabled: !controller.info.running

        onClicked: {
            controller.startService();
            service.notification(controller.info.server);
        }
    }

    ActionButton {
        ToolTip.text: qsTr("Stop sharing with all Home Assistant installations, including MQTT. Local sensor collection and icons continue.")
        text: "Stop"
        enabled: controller.info.running
        onClicked: controller.stopService()
    }

    ActionButton {
        ToolTip.text: qsTr("Restart sharing with the saved settings. All active API and MQTT connections will briefly disconnect.")
        text: "Restart"
        enabled: controller.info.running

        onClicked: {
            controller.restartService();
            service.notification(controller.info.server);
        }
    }
}
