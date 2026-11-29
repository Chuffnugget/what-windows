import QtQuick
import "widgets/homeassistant"
import "TemplateFields.js" as Templates

EntitySubscription {
    id: feed
    property string source: ""
    property string homeId: ""
    property string field: ""
    property bool enabledForWidget: false
    binding: ({installationId: homeId, template: source})
    watching: enabledForWidget && Templates.expression(source)
    readonly property var value: online && configured && row.available === true
        ? Templates.convert(field, row.state) : undefined
    readonly property string problem: !homeId ? qsTr("Choose a Home Assistant installation.")
        : !installation.connected ? qsTr("Home Assistant is offline.")
        : !installation.templates ? qsTr("Update the WHAT integration for widget templates.")
        : limitReached ? qsTr("Live subscription limit reached.")
        : row.message || (row.available === true && value === undefined ? qsTr("Invalid result for %1.").arg(field)
                          : value === undefined ? qsTr("Waiting for template…") : "")
}
