// qml/widgets/HomeMarkerWidget.qml
import QtQuick
import QtQuick.Layouts
import "../controls"

Item {
    id: root
    anchors.fill: parent

    // Injected by WidgetBoard
    property var board: null

    // Injected by WidgetBoard Loader
    property string widgetIdKey: ""
    property var widgetSettings: ({})

    // --- settings ---
    readonly property bool iconOnly: widgetSettings && widgetSettings.iconOnly === true

    function goHome() {
        if (board)
            board.goHome(widgetIdKey, true);
    }

    property string label: {
        const revision = board ? board.layoutRevision : 0;
        return board ? board.homeLabelFor(widgetIdKey) : qsTr("Home");
    }

    function activate() { goHome(); }

    RowLayout {
        anchors.fill: parent
        spacing: 8
        Glyph {
            objectName: "shortcutIcon"
            name: root.widgetSettings && root.widgetSettings.icon ? String(root.widgetSettings.icon) : "mdi:home-outline"
            ink: Theme.widgetIconColor(root.widgetSettings)
            Layout.alignment: root.iconOnly ? Qt.AlignHCenter : Qt.AlignLeft
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
        }
        Text {
            font.family: Theme.fontFamily
            objectName: "homeShortcutLabel"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            opacity: root.iconOnly ? 0 : 1
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 120 } }
            text: root.label
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontBody
            font.weight: Font.DemiBold
            color: Theme.ink
            elide: Text.ElideRight
        }
    }
}
