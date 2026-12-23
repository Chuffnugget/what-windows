pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import WHAT.Desktop as Desktop
import "../controls"

GridLayout {
    id: browser
    objectName: "haEntityBrowser"
    required property var desktop
    property string searchText: ""
    property var selected: null
    property bool added: false
    property string addError: ""
    readonly property bool wide: width >= 740
    columns: wide ? 2 : 1
    columnSpacing: Theme.spaceM
    rowSpacing: 0

    function choose(installation, row) {
        added = false;
        addError = "";
        selected = row ? {installation: installation, row: row, display: Desktop.Bindings.automaticDisplay(installation, row)} : null;
    }
    onSearchTextChanged: choose(null, null)

    Desktop.EntityPicker {
        id: picker
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: browser.wide && browser.selected ? browser.width * 0.55 : browser.width
        Layout.minimumWidth: 0
        visible: browser.wide || !browser.selected
        bridge: browser.desktop?.homeAssistant ?? null
        iconLibrary: browser.desktop?.iconLibrary ?? null
        liveResults: true
        showSearchField: false
        externalSearch: browser.searchText
        selectedEntityId: browser.selected?.row.entity_id ?? ""
        onChosen: (installation, row) => browser.choose(installation, row)
        onOnlineChanged: if (!online) browser.choose(null, null)
        onInstallationIdChanged: browser.choose(null, null)
        onDomainChanged: if (visible) browser.choose(null, null)
        onAreaIdChanged: if (visible) browser.choose(null, null)
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: browser.wide ? browser.width * 0.45 : browser.width
        color: Theme.surface
        visible: !!browser.selected
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.spaceM
            spacing: Theme.spaceS
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                    color: Theme.ink
                    text: qsTr("Live widget preview")
                    elide: Text.ElideRight
                }
                QuietButton {
                    objectName: "closeHaEntityPreview"
                    compact: true
                    text: browser.wide ? qsTr("Close") : qsTr("Back to results")
                    onClicked: browser.choose(null, null)
                }
            }
            Label {
                Layout.fillWidth: true
                color: Theme.secondary
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: (preview.item as Desktop.EntityWidget)?.actionRow?.actions?.length && browser.selected
                      ? qsTr("Controls operate the device in %1.").arg(browser.selected.installation.displayName) : ""
                visible: !!text
            }
            Loader {
                id: preview
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 0
                clip: true
                active: !!browser.selected && browser.visible
                sourceComponent: Desktop.EntityWidget {
                    objectName: "haEntityWidgetPreview"
                    widgetSettings: ({display: browser.selected?.display ?? {}})
                    definition: ({kind: "HaEntity", control: true})
                    bridge: browser.desktop?.homeAssistant ?? null
                    iconLibrary: browser.desktop?.iconLibrary ?? null
                    board: ({editing: false})
                    activeOnBoard: browser.visible
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: browser.addError ? Theme.warning : Theme.muted
                font.pixelSize: Theme.fontCaption
                textFormat: Text.PlainText
                text: !browser.desktop?.enabled ? qsTr("Enable WHAT Desktop in Modules to add this widget.") : browser.addError
                visible: !!text
            }
            ActionButton {
                objectName: "addHaEntityToDesktop"
                Layout.alignment: Qt.AlignRight
                primary: true
                text: browser.added ? qsTr("Added to WHAT Desktop") : qsTr("Add to WHAT Desktop")
                enabled: !!browser.selected && picker.online && browser.desktop.enabled && !browser.added
                onClicked: {
                    const target = browser.selected;
                    if (!target || target.installation.id !== picker.installationId) return;
                    browser.added = browser.desktop.addEntityWidget(target.installation.id, target.row);
                    browser.addError = browser.added ? "" : browser.desktop.lastError || qsTr("Could not add this widget.");
                }
            }
        }
    }
}
