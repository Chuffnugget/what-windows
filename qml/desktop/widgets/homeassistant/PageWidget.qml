import QtQuick
import QtQuick.Layouts
import "../../controls"

ColumnLayout {
    id: page
    property var board: null
    property bool inCard: false
    spacing: Theme.spaceS
    property var widgetSettings: ({})
    readonly property var target: widgetSettings.action || ({})
    readonly property var bridge: backendManager.homeAssistant
    readonly property var site: bridge ? bridge.installations.find(item => item.id === target.installationId) || ({}) : ({})
    readonly property var destination: bridge ? bridge.pages.find(item => item.id === target.service) || ({}) : ({})
    property string message: ""
    readonly property string reason: {
        if (target.reviewRequired) return qsTr("Review imported shortcut in widget properties.");
        if (!destination.id || !site.id) return qsTr("Choose a home and page in widget properties.");
        if (!site.enabled) return qsTr("This home is disabled. Check its connection settings.");
        if (!site.supported) return qsTr("Reconnect this home and check Desktop sharing.");
        if (!site.webAvailable) return qsTr("Set a Home Assistant URL in System → Network.");
        return "";
    }
    onTargetChanged: message = ""
    onReasonChanged: message = ""
    property string widgetIdKey: ""
    Item { Layout.fillHeight: true }
    PanelLabel {
        Layout.fillWidth: true
        visible: !page.inCard && !!text
        text: page.site.displayName || ""
    }
    ReadingLabel {
        Layout.fillWidth: true
        visible: !!text
        text: page.destination.name || ""
        font.pixelSize: page.height >= 160 ? Theme.fontMetric : Theme.fontHeading
    }
    PanelLabel {
        Layout.fillWidth: true
        visible: !!text
        text: page.reason || page.message
        color: Theme.warning
    }
    QuietButton {
        Layout.alignment: Qt.AlignLeft
        visible: (!page.destination.id || !page.site.id || !!page.target.reviewRequired) && !!page.widgetIdKey && typeof page.board?.openInspector === "function"
        text: qsTr("Choose page")
        onClicked: page.board.openInspector("widget",page.widgetIdKey)
    }
    ActionButton {
        Layout.alignment: Qt.AlignLeft
        visible: !!page.destination.id && !!page.site.id && !page.target.reviewRequired
        compact: page.height < 135
        Accessible.name: qsTr("Open %1 · %2").arg(page.destination.name || "").arg(page.site.displayName || "")
        glyph: "arrowRight"
        text: qsTr("Open page")
        enabled: !!page.board && !page.board.editing && !page.reason
        onClicked: if (!page.bridge.openPage(page.site.id, page.destination.id)) page.message = qsTr("Could not open this page.")
    }
    Item { Layout.fillHeight: true }
}
