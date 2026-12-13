import QtQuick
import QtQuick.Layouts
import "../../controls"

ColumnLayout {
    id: page
    property var board: null
    property var widgetSettings: ({})
    readonly property var target: widgetSettings.action || ({})
    readonly property var bridge: backendManager.homeAssistant
    readonly property var site: bridge ? bridge.installations.find(item => item.id === target.installationId) || ({}) : ({})
    readonly property var destination: bridge ? bridge.pages.find(item => item.id === target.service) || ({}) : ({})
    property string message: ""
    onTargetChanged: message = ""
    property string widgetIdKey: ""
    PanelLabel { Layout.fillWidth: true; text: page.site.displayName || qsTr("Choose a Home Assistant page in widget properties.") }
    ReadingLabel { Layout.fillWidth: true; visible: !!page.destination.name; text: page.destination.name || "" }
    QuietButton {
        Layout.alignment: Qt.AlignLeft
        visible: !page.destination.id && !!page.widgetIdKey && typeof page.board?.openInspector === "function"
        text: qsTr("Choose page")
        onClicked: page.board.openInspector("widget",page.widgetIdKey)
    }
    ActionButton {
        Layout.fillWidth: true
        visible: !!page.destination.id
        glyph: "arrowRight"
        text: qsTr("Open page")
        enabled: !!page.board && !page.board.editing && !!page.site.webAvailable && !!page.site.supported && !!page.destination.id && !page.target.reviewRequired
        onClicked: if (!page.bridge.openPage(page.site.id, page.destination.id)) page.message = qsTr("Could not open this page.")
    }
    PanelLabel { Layout.fillWidth: true; text: page.target.reviewRequired ? qsTr("Review imported shortcut in widget properties.") : page.message; visible: !!text }
}
