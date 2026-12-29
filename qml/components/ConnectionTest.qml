pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: test
    required property var controller
    required property string route
    required property var configuration
    property string password: ""
    property bool clearPassword: false
    property string pending: ""
    property string result: ""
    property string notice: ""
    property bool success: false
    readonly property string stamp: JSON.stringify(configuration)
    readonly property string homeId: route === "mqtt" ? configuration?.id || "" : ""
    readonly property var savedHome: homeId ? controller.installationConfiguration.find(row => row.id === homeId) : null
    readonly property bool keepsPassword: !clearPassword && !!savedHome && !!configuration?.mqtt
        && controller.canReuseBrokerPassword(savedHome, configuration.mqtt)
    readonly property int savedRevision: keepsPassword && !password ? savedHome?.brokerRevision ?? 0 : 0
    spacing: Theme.spaceS

    function reset() {
        notice = ""
        clearTest()
    }
    function clearTest() {
        pending = ""
        result = ""
        success = false
    }
    onStampChanged: reset()
    onPasswordChanged: reset()
    onClearPasswordChanged: reset()
    onKeepsPasswordChanged: reset()
    onSavedRevisionChanged: reset()
    onEnabledChanged: if (!enabled) reset()
    onVisibleChanged: if (!visible) reset()

    QuietButton {
        objectName: test.objectName + "Button"
        text: test.pending ? qsTr("Testing…") : test.route === "lan" ? qsTr("Test LAN connection")
            : test.route === "cloud" ? qsTr("Test cloud connection")
            : test.route === "webCloud" ? qsTr("Test cloud fallback")
            : test.keepsPassword && !test.password ? qsTr("Test MQTT with saved password")
            : test.route === "mqtt" ? qsTr("Test MQTT connection") : qsTr("Test connection")
        enabled: !test.pending
        onClicked: {
            test.forceActiveFocus()
            test.reset()
            test.pending = test.controller.testConnection(test.route, test.configuration, test.password, test.clearPassword)
            if (!test.pending) test.result = qsTr("Other tests are running. Try again shortly.")
        }
    }
    HintLabel {
        objectName: test.objectName + "Result"
        visible: !!text
        Layout.fillWidth: true
        color: test.success ? Theme.accent : Theme.warning
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        text: test.result || test.notice
    }
    Connections {
        target: test.controller
        function onLanEndpointChanged() {
            // Forget the request ID as well, so a late reply cannot restore a stale result.
            // Applying a port can still have a separate failure notice during rollback.
            if (test.route === "lan") test.clearTest()
        }
        function onConnectionTestFinished(request, ok, message) {
            if (request !== test.pending) return
            test.pending = ""
            test.success = ok
            test.result = message
        }
    }
}
