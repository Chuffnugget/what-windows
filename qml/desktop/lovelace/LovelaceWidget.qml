import QtQuick
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"

ColumnLayout {
    id: root
    property var board: null
    property var widgetSettings: ({})
    property string widgetIdKey: ""
    property bool activeOnBoard: false
    readonly property var display: widgetSettings.display || ({})
    readonly property var parsed: widgetSettings.lovelaceYaml
        ? backendManager.parseLovelaceYaml(widgetSettings.lovelaceYaml) : null
    readonly property bool valid: !!parsed && !parsed.error && !parsed.document.views
    readonly property bool retainOffscreen: cardLoader.status === Loader.Ready && !!cardLoader.item?.retainOffscreen
    spacing: Theme.spaceS

    PanelLabel {
        Layout.fillWidth: true
        visible: !root.valid || !!root.display.reviewRequired || !root.display.installationId
        text: root.parsed?.error || (root.valid ? qsTr("Review this card and its home before using controls.")
            : qsTr("Paste a Home Assistant card. Use Profiles to import a whole dashboard."))
    }
    QuietButton {
        visible: !root.valid || !!root.display.reviewRequired || !root.display.installationId
        text: root.valid ? qsTr("Review card") : qsTr("Card YAML")
        onClicked: root.board?.openLovelace("card", root.widgetIdKey)
    }
    WidgetScroll {
        id: scroll
        visible: root.valid
        Layout.fillHeight: true
        Layout.fillWidth: true
        contentHeight: cardLoader.height
        Loader {
            id: cardLoader
            active: root.valid
            width: scroll.availableWidth
            sourceComponent: LovelaceCard {
                card: root.parsed?.document || ({})
                viewport: scroll.contentItem
                board: root.board
                installationId: root.display.installationId || ""
                live: root.activeOnBoard && !!installationId
                reviewRequired: !!root.display.reviewRequired || !installationId
                onEditCard: root.board?.openLovelace("card", root.widgetIdKey)
            }
        }
    }
}
