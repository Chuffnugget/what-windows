import QtQuick
import QtQuick.Layouts
import "../../controls"

ColumnLayout {
    id: editor
    property var board: null
    property var widget: null
    readonly property var bridge: backendManager.homeAssistant
    readonly property var target: widget && widget.settings ? widget.settings.action || ({}) : ({})
    readonly property var sites: bridge ? bridge.installations : []
    readonly property var pages: bridge ? bridge.pages : []
    readonly property string installationId: target.installationId || (!target.reviewRequired && !target.service && bridge
                                                                      ? bridge.defaultInstallationId : "")
    function save(site, page) {
        if (board && widget && site && page)
            board.patchWidgetSettings(widget.idKey, {action: {installationId:site.id, installationName:site.name, service:page.id}});
    }
    PanelLabel { Layout.fillWidth: true; text: qsTr("Open this installation’s Home Assistant page in your browser.") }
    ChoiceBox {
        id: site
        objectName: "desktopPageInstallation"
        Layout.fillWidth: true
        model: editor.sites
        textRole: "displayName"
        currentIndex: editor.sites.findIndex(item => item.id === editor.installationId)
        displayText: currentIndex < 0 ? qsTr("Choose an installation") : currentText
        Accessible.name: qsTr("Home Assistant installation")
        onActivated: index => editor.save(editor.sites[index], editor.pages.find(item => item.id === editor.target.service) || editor.pages[0])
    }
    ChoiceBox {
        Layout.fillWidth: true
        model: editor.pages
        textRole: "name"
        currentIndex: editor.pages.findIndex(item => item.id === editor.target.service)
        displayText: currentIndex < 0 ? qsTr("Choose a page") : currentText
        enabled: site.currentIndex >= 0
        Accessible.name: qsTr("Home Assistant page")
        onActivated: index => editor.save(editor.sites[site.currentIndex], editor.pages[index])
    }
    PanelLabel {
        Layout.fillWidth: true
        visible: editor.target.reviewRequired === true || (site.currentIndex >= 0 && !editor.sites[site.currentIndex]?.webAvailable)
        text: editor.target.reviewRequired ? qsTr("Select the page again to enable this imported shortcut.")
                                           : qsTr("Check that this installation is connected and has a URL under Home Assistant → Settings → System → Network. If you restricted this PC’s access, allow at least one entity under WHAT → Configure → Shared entities.")
    }
}
