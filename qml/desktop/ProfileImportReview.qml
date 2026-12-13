import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "controls"

GridPopup {
    id: review
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(540, parent ? parent.width - 32 : 540)
    height: Math.min(560, parent ? parent.height - 32 : 560)
    padding: 20
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    property var destinations: ({})
    readonly property var sources: backendManager.importSources
    readonly property var houses: backendManager.homeAssistant ? backendManager.homeAssistant.installations : []
    onSourcesChanged: {
        if (sources && sources.length) {
            destinations = {};
            open();
        } else {
            close();
        }
    }
    onClosed: backendManager.cancelProfileImport()
    background: Rectangle {
        color: Theme.surface
        border.color: Theme.outline
        radius: Theme.cornerRadius
    }

    contentItem: ColumnLayout {
        spacing: 12
        Label {
            text: qsTr("Choose Home Assistant installations")
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 20
            font.bold: true
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.muted
            text: qsTr("Map each home in this layout to one of yours, or leave it unassigned. Review each imported action in its widget editor before using it.")
        }
        ScrollView {
            id: sourceScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            Column {
                width: sourceScroll.availableWidth
                spacing: 14
                Repeater {
                    model: review.sources
                    Column {
                        id: slotGroup
                        required property var modelData
                        width: sourceScroll.availableWidth
                        spacing: 6
                        Label {
                            width: parent.width
                            text: {
                                const source = slotGroup.modelData;
                                if (!source.name) return source.slot;
                                return review.sources.filter(item => item.name === source.name).length > 1
                                    ? qsTr("%1 (%2)").arg(source.name).arg(source.slot) : source.name;
                            }
                            textFormat: Text.PlainText
                            font.bold: true
                            color: Theme.ink
                            wrapMode: Text.WrapAnywhere
                        }
                        ChoiceBox {
                            id: houseChoice
                            objectName: "desktopImportInstallation-" + slotGroup.modelData.slot
                            width: parent.width
                            model: [qsTr("Leave unassigned")].concat(review.houses.map(house => house.displayName))
                            currentIndex: 1 + review.houses.findIndex(house => house.id === review.destinations[slotGroup.modelData.slot])
                            onActivated: index => {
                                const result = Object.assign({}, review.destinations);
                                result[slotGroup.modelData.slot] = index > 0 ? review.houses[index - 1].id : "";
                                review.destinations = result;
                            }
                        }
                        Label {
                            width: parent.width
                            textFormat: Text.PlainText
                            text: slotGroup.modelData.targets.join("\n")
                            wrapMode: Text.WrapAnywhere
                            color: Theme.secondary
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            QuietButton { text: qsTr("Cancel"); onClicked: backendManager.cancelProfileImport() }
            ActionButton { text: qsTr("Import profile"); onClicked: backendManager.finishProfileImport(review.destinations) }
        }
    }
}
