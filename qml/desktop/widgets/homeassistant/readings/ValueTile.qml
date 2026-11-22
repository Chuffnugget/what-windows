import QtQuick
import QtQuick.Layouts
import ".."
import "../controls/EntityPresentation.js" as Presentation
import "../../../controls"

RowLayout {
    id: root
    property var tile: null
    readonly property string kind: tile?.definition?.kind || ""
    readonly property var row: tile?.displayRow || ({})
    readonly property bool rawAttribute: !!tile?.sourceBinding?.attribute
    readonly property bool present: !!tile?.hasReading
    readonly property bool away: ["not_home","away"].includes(String(tile?.value))
    readonly property bool active: present && !["off","idle","not_home","false","0"].includes(String(tile.value))
    readonly property bool eventMode: kind === "HaEvent" && !rawAttribute
    readonly property bool presenceMode: kind === "HaPresence" && !rawAttribute
    readonly property date stamp: new Date(eventMode && present ? String(tile.value) : NaN)
    spacing: Theme.spaceM
    Rectangle {
        visible: root.presenceMode || root.kind === "HaIndicator" || root.eventMode
        implicitWidth: 42
        implicitHeight: 42
        radius: root.kind === "HaIndicator" ? width / 2 : 11
        readonly property color tone: root.present && !root.away && root.active ? Theme.accent : Theme.muted
        color: Theme.wash(tone)
        Rectangle {
            visible: root.kind === "HaIndicator"
            anchors.centerIn: parent
            width: 14
            height: width
            radius: width / 2
            color: root.active ? parent.tone : "transparent"
            border.color: parent.tone
            border.width: 2
        }
        Glyph {
            anchors.centerIn: parent
            width: 23
            height: width
            visible: root.presenceMode || root.eventMode
            name: root.eventMode ? "mdi:calendar-clock" : root.away ? "mdi:home-export-outline" : "mdi:account-circle-outline"
            ink: parent.tone
            iconLibrary: root.tile?.iconLibrary ?? null
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        spacing: 2
        ReadingLabel {
            Layout.fillWidth: true
            text: {
                if (!root.present) return "—";
                if (root.presenceMode && root.away) return qsTr("Away");
                if (root.presenceMode && root.tile.value === "home") return qsTr("Home");
                if (root.eventMode && root.row.attributes?.event_type) return Presentation.humanState(root.row.attributes.event_type);
                if (root.eventMode && !isNaN(root.stamp.getTime())) return Qt.formatTime(root.stamp, Qt.locale().timeFormat(Locale.ShortFormat));
                if (root.kind === "HaIndicator" && !root.rawAttribute) return Presentation.stateLabel(root.row, root.tile.valueText);
                return root.tile.valueText;
            }
        }
        PanelLabel {
            Layout.fillWidth: true
            visible: root.eventMode && !isNaN(root.stamp.getTime())
            text: visible ? Qt.formatDateTime(root.stamp, Qt.locale().dateTimeFormat(Locale.ShortFormat)) : ""
        }
    }
}
