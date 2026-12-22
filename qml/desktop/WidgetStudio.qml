pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "controls"
import "widgets/homeassistant"

Popup {
    id: studio
    objectName: "widgetStudio"
    required property var board
    parent: Overlay.overlay
    popupType: Popup.Item
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: width > 1100 ? 40 : 20
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { color: Theme.canvas }
    property string page: "gallery"
    readonly property var widget: board.selectedWidget
    readonly property bool configuring: page === "properties" && !!widget

    function begin() {
        if (!board.profileReady || board.isDashboard || board.exiting) return;
        board.prepareStudio();
        page = "gallery";
        open();
    }
    function configure(id) {
        if (!id) return;
        board.selectWidget(id);
        board.centerOnWidgetId(id);
        page = "properties";
    }
    function choose(entry) {
        if (entry.kind === "HaEntity") {
            page = "entities";
        } else if (entry.kind === "HaLovelace") {
            close();
            board.openLovelace("import");
        } else {
            configure(board.addWidget(entry.kind, undefined, undefined, undefined, false));
        }
    }
    Connections {
        target: studio.board
        function onProfileApplied() { studio.close(); }
        function onExitingChanged() { if (studio.board.exiting) studio.close(); }
        function onLinkPickingChanged() { if (studio.board.linkPicking) studio.close(); }
        function onInspectorOpenChanged() { if (studio.board.inspectorOpen) studio.close(); }
        function onLovelaceRequested() { studio.close(); }
        function onWidgetLimitReached() { studio.close(); }
    }
    onWidgetChanged: if (visible && !widget && page === "properties") page = "gallery"
    onClosed: if (!board.exiting && !board.inspectorOpen) board.forceActiveFocus()
    contentItem: ColumnLayout {
        spacing: Theme.spaceL
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceM
            QuietButton {
                objectName: "studioBack"
                visible: studio.page !== "gallery"
                text: studio.configuring ? qsTr("Add another") : qsTr("Back")
                onClicked: studio.page = "gallery"
            }
            Label {
                Layout.fillWidth: true
                text: studio.configuring ? studio.widget.title : studio.page === "entities"
                    ? qsTr("Home Assistant entities") : qsTr("Add a widget")
                textFormat: Text.PlainText
                font.pixelSize: Theme.fontHeading
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                color: Theme.ink
            }
            QuietButton {
                visible: !!studio.widget && studio.page === "gallery"
                text: qsTr("Edit selected widget")
                onClicked: studio.configure(studio.widget.idKey)
            }
            ActionButton {
                objectName: "studioDone"
                primary: studio.configuring
                text: studio.configuring ? qsTr("Done") : qsTr("Close")
                onClicked: studio.close()
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            Layout.minimumWidth: 0
            active: studio.visible
            sourceComponent: studio.configuring ? properties : studio.page === "entities" ? entities : gallery
            onLoaded: if (!studio.configuring) item.focusSearch()
        }
    }
    Component {
        id: gallery
        WidgetGallery {
            board: studio.board
            onPicked: entry => studio.choose(entry)
        }
    }
    Component {
        id: entities
        EntityPicker {
            bridge: backendManager.homeAssistant
            onChosen: (installation, row) => studio.configure(studio.board.addEntityWidget(installation, row, undefined, false))
        }
    }
    Component {
        id: properties
        RowLayout {
            spacing: Theme.spaceL
            Rectangle {
                id: preview
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                radius: Theme.cardRadius
                color: Theme.field
                border.color: Theme.separator
                clip: true
                Label {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: Theme.spaceL
                    text: qsTr("On your board")
                    color: Theme.secondary
                }
                ShaderEffectSource {
                    anchors.centerIn: parent
                    sourceItem: studio.visible && studio.widget ? studio.board.selectedCardItem() : null
                    live: studio.visible
                    readonly property real ratio: Math.max(0, Math.min(1, (preview.width - 32) / Math.max(1, sourceItem?.width ?? 1),
                        (preview.height - 96) / Math.max(1, sourceItem?.height ?? 1)))
                    width: (sourceItem?.width ?? 0) * ratio
                    height: (sourceItem?.height ?? 0) * ratio
                }
                Label {
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottomMargin: Theme.spaceL
                    text: studio.widget ? qsTr("%1 × %2").arg(Math.round(studio.widget.width)).arg(Math.round(studio.widget.height)) : ""
                    color: Theme.muted
                }
            }
            WidgetInspector {
                objectName: "fullscreenWidgetProperties"
                board: studio.board
                Layout.fillHeight: true
                Layout.preferredWidth: Math.min(580, Math.max(352, studio.availableWidth * 0.42))
            }
        }
    }
}
