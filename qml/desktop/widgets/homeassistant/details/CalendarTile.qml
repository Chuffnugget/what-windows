import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ".."
import "../../../controls"

DetailView {
    id: calendar
    kind: "calendar"
    intervalMs: 300000
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 4
        model: calendar.detailData.events || []
        ScrollBar.vertical: ScrollBar { id: bar }
        delegate: RowLayout {
            id: eventRow
            required property var modelData
            readonly property string start: String(modelData.start || "")
            readonly property bool allDay: /^\d{4}-\d\d-\d\d$/.test(start)
            // A date-only event is a local calendar day, even west of UTC.
            readonly property date date: new Date(allDay ? start + "T12:00:00" : start)
            readonly property bool validDate: !isNaN(date.getTime())
            width: Math.max(0, list.width - (bar.visible ? bar.width : 0))
            height: 42
            spacing: Theme.spaceM
            Rectangle {
                implicitWidth: 40
                implicitHeight: 40
                radius: 8
                color: Theme.wash(Theme.timeInk)
                Column {
                    anchors.centerIn: parent
                    PanelLabel {
                        anchors.horizontalCenter: parent.horizontalCenter
                        font.pixelSize: Theme.fontLabel
                        color: Theme.timeInk
                        text: eventRow.validDate ? Qt.formatDate(eventRow.date, "MMM").toLocaleUpperCase() : ""
                    }
                    PanelLabel {
                        anchors.horizontalCenter: parent.horizontalCenter
                        font.weight: Font.DemiBold
                        color: Theme.ink
                        text: eventRow.validDate ? String(eventRow.date.getDate()) : "—"
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 1
                PanelLabel {
                    Layout.fillWidth: true
                    text: eventRow.modelData.summary || qsTr("Event")
                    color: Theme.ink
                    font.weight: Font.DemiBold
                    maximumLineCount: 1
                    elide: Text.ElideRight
                }
                PanelLabel {
                    Layout.fillWidth: true
                    text: eventRow.allDay ? qsTr("All day") : eventRow.validDate ? Qt.formatTime(eventRow.date, Qt.locale().timeFormat(Locale.ShortFormat)) : eventRow.start
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
        PanelLabel { visible: calendar.ready && !calendar.pending && !calendar.message && !list.count; text: qsTr("No upcoming events") }
    }
}
