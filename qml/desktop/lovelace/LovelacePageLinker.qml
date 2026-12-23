pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

// A local navigation widget. All indices here are positions in the public
// page list, never raw YAML indices. A directly linked subview has page -1.
Rectangle {
    id: linker
    objectName: "lovelacePageLinker"
    required property int page
    required property var pages
    required property string title
    required property string icon
    required property string dashboardTitle
    required property string home
    signal jump(int position)
    signal back()

    readonly property bool compact: width < 560
    readonly property bool hasLinks: pages.length > (page < 0 ? 0 : 1)
    readonly property bool pair: pages.length === 2 && page >= 0
    readonly property string counter: page < 0 || !hasLinks ? "" : qsTr("Page %1 of %2").arg(page + 1).arg(pages.length)
    implicitHeight: content.implicitHeight + 2 * Theme.spaceM
    radius: Theme.cardRadius
    color: Theme.surface
    border.color: Theme.cardEdge

    RowLayout {
        id: content
        anchors.fill: parent
        anchors.margins: Theme.spaceM
        spacing: linker.compact ? Theme.spaceXs : Theme.spaceM
        ActionButton {
            objectName: "lovelacePageBack"
            visible: linker.page < 0
            glyph: "mdi:arrow-left"
            text: linker.compact ? "" : qsTr("Back")
            Accessible.name: qsTr("Back")
            ToolTip.text: Accessible.name
            onClicked: linker.back()
        }
        Rectangle {
            visible: !linker.compact && linker.page >= 0
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            color: Theme.selected
            radius: Theme.cornerRadius
            Glyph {
                anchors.centerIn: parent
                width: 23
                height: width
                name: linker.icon.startsWith("mdi:") ? linker.icon : "dashboard"
                ink: Theme.accent
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 1
            Text {
                objectName: "lovelacePageTitle"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: linker.title
                color: Theme.ink
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.family: Theme.fontFamily
                font.pixelSize: linker.compact ? Theme.fontSection : Theme.fontHeading
                font.weight: Font.DemiBold
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: Theme.spaceS
                Text {
                    objectName: "lovelaceDashboardHome"
                    text: linker.home
                    visible: !!text
                    Layout.maximumWidth: linker.width * 0.24
                    Layout.minimumWidth: Math.min(implicitWidth, 52)
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                    color: Theme.secondary
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    Accessible.name: qsTr("Dashboard home · %1").arg(text)
                    ToolTip.text: text
                    ToolTip.visible: sourceHover.hovered
                    ToolTip.delay: Theme.toolTipDelay
                    HoverHandler { id: sourceHover }
                }
                Text {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: [linker.counter, linker.dashboardTitle].filter(Boolean).join("   ·   ")
                    visible: !!text
                    color: Theme.secondary
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
            }
        }
        ActionButton {
            objectName: "lovelacePreviousPage"
            visible: linker.pair ? linker.page === 1 : linker.hasLinks && linker.page >= 0 && linker.width >= 400
            enabled: linker.page > 0
            Layout.maximumWidth: linker.width * 0.48
            glyph: linker.pair ? "mdi:arrow-left" : "mdi:chevron-left"
            text: linker.pair ? qsTr("Go to %1").arg(linker.pages[0]) : ""
            Accessible.name: enabled ? qsTr("Previous page · %1").arg(linker.pages[linker.page - 1]) : qsTr("Previous page")
            ToolTip.text: Accessible.name
            onClicked: linker.jump(linker.page - 1)
        }
        ChoiceBox {
            objectName: "lovelaceJumpToPage"
            visible: linker.hasLinks && !linker.pair
            Layout.preferredWidth: linker.compact ? 136 : 200
            Layout.minimumWidth: 0
            model: linker.pages
            currentIndex: linker.page
            displayText: qsTr("Jump to page")
            Accessible.name: displayText
            wheelEnabled: false
            onActivated: index => {
                // Selecting another page moves the camera. The control still
                // belongs to its original page if both remain on screen.
                currentIndex = Qt.binding(() => linker.page);
                linker.jump(index);
            }
        }
        ActionButton {
            objectName: "lovelaceNextPage"
            visible: linker.pair ? linker.page === 0 : linker.hasLinks && linker.page >= 0 && linker.width >= 400
            enabled: linker.page >= 0 && linker.page + 1 < linker.pages.length
            Layout.maximumWidth: linker.width * 0.48
            glyph: linker.pair ? "mdi:arrow-right" : "mdi:chevron-right"
            text: linker.pair ? qsTr("Go to %1").arg(linker.pages[1]) : ""
            Accessible.name: enabled ? qsTr("Next page · %1").arg(linker.pages[linker.page + 1]) : qsTr("Next page")
            ToolTip.text: Accessible.name
            onClicked: linker.jump(linker.page + 1)
        }
    }
}
