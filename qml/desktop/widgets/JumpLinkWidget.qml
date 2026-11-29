import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

Item {
    id: root
    anchors.fill: parent
    property var board: null
    property string widgetIdKey: ""
    property var widgetSettings: ({})
    readonly property string targetIdKey: widgetSettings && widgetSettings.targetIdKey ? String(widgetSettings.targetIdKey) : ""
    readonly property bool picking: board && board.linkPicking && board.linkPickSourceIdKey === widgetIdKey
    readonly property string destinationTitle: {
        const revision = board ? board.layoutRevision : 0;
        return targetTitle();
    }
    readonly property bool iconOnly: widgetSettings && widgetSettings.iconOnly === true
    property string label: {
        const revision = board ? board.layoutRevision : 0;
        const picking = root.picking;
        return board ? board.jumpLabelFor(widgetIdKey) : qsTr("Choose destination");
    }
    function targetTitle() {
        return board && targetIdKey.length ? board.titleForWidgetId(targetIdKey) : "";
    }
    function beginLinkPick() {
        if (board)
            board.beginLinkPick(widgetIdKey, "targetIdKey");
    }
    function clearLink() {
        if (board)
            board.patchWidgetSettings(widgetIdKey, {
                targetIdKey: ""
            });
    }
    function jump() {
        if (board && destinationTitle.length)
            board.centerOnWidgetId(targetIdKey, widgetSettings);
    }
    function activate() {
        if (!board)
            return;
        if (picking)
            board.cancelLinkPick();
        else if (destinationTitle.length)
            jump();
        else
            beginLinkPick();
    }
    RowLayout {
        anchors.fill: parent
        spacing: 8
        Glyph {
            objectName: "shortcutIcon"
            name: root.widgetSettings && root.widgetSettings.icon ? String(root.widgetSettings.icon) : "mdi:arrow-top-right"
            ink: Theme.widgetIconColor(root.widgetSettings)
            Layout.alignment: root.iconOnly ? Qt.AlignHCenter : Qt.AlignLeft
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
        }
        Text {
            font.family: Theme.fontFamily
            objectName: "jumpShortcutLabel"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            opacity: root.iconOnly ? 0 : 1
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 120 } }
            text: root.label
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontBody
            font.weight: Font.DemiBold
            color: root.destinationTitle.length || root.picking ? Theme.ink : Theme.secondary
            elide: Text.ElideRight
        }
    }
}
