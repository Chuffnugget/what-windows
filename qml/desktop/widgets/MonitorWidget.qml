pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../controls"

WidgetScroll {
    id: monitorCard
    objectName: "desktopMonitorControls"
    property var board: null
    property string widgetIdKey: ""
    property var widgetSettings: ({})
    property bool activeOnBoard: false

    ColumnLayout {
        width: Math.max(0, monitorCard.availableWidth - Theme.spaceM)
        spacing: Theme.spaceS
        MonitorInspector {
            id: picker
            Layout.fillWidth: true
            enabled: monitorCard.activeOnBoard && !monitorCard.board?.editing
            inCard: true
            board: monitorCard.board
            widget: ({idKey: monitorCard.widgetIdKey, settings: monitorCard.widgetSettings})
        }
        MonitorControls {
            Layout.fillWidth: true
            displayState: picker.displays
            monitorId: picker.monitorId
            enabled: picker.enabled && !!monitorCard.board && !monitorCard.board.exiting
            onRequested: args => backendManager.localDisplayCommand(args)
        }
    }
}
