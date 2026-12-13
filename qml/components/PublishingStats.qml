import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: panel

    required property var controller
    required property bool active
    property var snapshot: ({})
    property string selectedId: ""
    property var installations: []
    readonly property var report: (selectedId && (snapshot.homes || []).find(home => home.id === selectedId))
                                  || snapshot.summary || ({})
    readonly property real seconds: Math.max(report.seconds || 0, 1)
    readonly property real rate: (report.changed || 0) / seconds
    spacing: Theme.spaceM

    Connections {
        target: panel.controller
        enabled: panel.active
        function onPublishingStatsReady(data) {
            const choices = [{id: "", name: qsTr("All installations")}]
            const homes = panel.controller.installationConfiguration
            for (const home of data.homes)
                choices.push({id: home.id, name: homes.find(row => row.id === home.id)?.displayName || home.name || home.id})
            // Keep the picker stable while someone is browsing homes.
            if (JSON.stringify(choices) !== JSON.stringify(panel.installations)) {
                panel.installations = choices
                if (!choices.some(home => home.id === panel.selectedId))
                    panel.selectedId = ""
            }
            panel.snapshot = data
        }
    }

    Timer {
        running: panel.active
        interval: 2000
        repeat: true
        triggeredOnStart: true
        onTriggered: panel.controller.requestPublishingStats()
    }

    RowLayout {
        Layout.fillWidth: true
        ChoiceBox {
            objectName: "publishingInstallation"
            Layout.fillWidth: true
            Layout.maximumWidth: 350
            model: panel.installations
            textRole: "name"
            currentIndex: Math.max(0, panel.installations.findIndex(home => home.id === panel.selectedId))
            onActivated: index => panel.selectedId = panel.installations[index].id
        }
        Item { Layout.fillWidth: true }
        HintLabel {
            text: panel.report.seconds ? qsTr("Last %1 s").arg(Math.round(panel.seconds))
                                       : qsTr("Waiting for data")
        }
    }

    component Metric: ColumnLayout {
        required property string caption
        required property string amount
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: Theme.spaceS
        Text {
            text: parent.caption
            font.pixelSize: Theme.fontCaption
            color: Theme.secondary
        }
        Text {
            text: parent.amount
            font.pixelSize: Theme.fontHeading
            font.weight: Font.DemiBold
            color: Theme.accent
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: width >= 610 ? 4 : 2
        columnSpacing: Theme.spaceL
        rowSpacing: Theme.spaceM
        Metric {
            caption: qsTr("Changes / sec")
            amount: panel.rate.toLocaleString(Qt.locale(), "f", 2)
        }
        Metric {
            caption: qsTr("Estimated / day")
            amount: (panel.rate * 86400).toLocaleString(Qt.locale(), "f", 0)
        }
        Metric {
            caption: qsTr("Changes held")
            amount: Number(panel.report.held || 0).toLocaleString(Qt.locale(), "f", 0)
        }
        Metric {
            caption: qsTr("Payload / sec")
            amount: qsTr("%1 KiB").arg(((panel.report.bytes || 0) / 1024 / panel.seconds).toFixed(2))
        }
    }

    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("The daily estimate counts sensor changes sent to each installation at this rate. Home Assistant may record a different number. Publishing rules can hold changes until the next update or until a reading crosses its threshold.")
    }

    component Ranking: ColumnLayout {
        id: ranking

        required property string heading
        required property var rows
        Layout.fillWidth: true
        visible: rows.length > 0
        spacing: Theme.spaceS
        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: ranking.heading
                color: Theme.ink
                font.weight: Font.DemiBold
                font.pixelSize: Theme.fontBody
            }
            HintLabel { text: qsTr("Changes") }
        }
        Repeater {
            model: ranking.rows
            delegate: RowLayout {
                id: row

                required property var modelData
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: row.modelData.id ? [row.modelData.source, row.modelData.name || row.modelData.id].filter(Boolean).join(" · ")
                                           : row.modelData.source || qsTr("Other")
                    elide: Text.ElideRight
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    HoverHandler { id: hover }
                    ToolTip.visible: hover.hovered && !!row.modelData.id
                    ToolTip.delay: Theme.toolTipDelay
                    ToolTip.text: row.modelData.id || ""
                }
                Text {
                    text: Number(row.modelData.changes).toLocaleString(Qt.locale(), "f", 0)
                    font.pixelSize: Theme.fontBody
                    color: Theme.ink
                }
            }
        }
    }

    Ranking {
        heading: qsTr("Most active sensors")
        rows: panel.report.sensors || []
    }
    Ranking {
        heading: qsTr("By module")
        rows: panel.report.modules || []
    }
    HintLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Initial sync sent %1 readings. The payload includes these readings and heartbeat messages before transport overhead. The change rate excludes initial sync.").arg(panel.report.initial || 0)
    }
}
