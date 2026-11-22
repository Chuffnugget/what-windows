import QtQuick
import QtQuick.Layouts
import ".."
import "EntityPresentation.js" as Presentation
import "../Bindings.js" as Bindings
import "../../../controls"

ColumnLayout {
    id: root
    property var tile: null
    property var draft: ({})
    readonly property var spec: tile ? tile.primaryField : ({})
    readonly property var fieldValues: {
        if (!tile || !spec.name || Object.prototype.hasOwnProperty.call(draft, spec.name)) return draft;
        if (Bindings.secret(spec)) return {};
        const reported = Presentation.fieldValue(tile.actionRow || {}, spec.name);
        return reported == null ? {} : {[spec.name]: reported};
    }
    readonly property string identity: tile ? tile.actionContext : ""
    onIdentityChanged: draft = ({})
    spacing: Theme.spaceXs
    ReadingLabel {
        Layout.fillWidth: true
        font.pixelSize: root.tile?.definition?.kind === "HaDate" ? Theme.fontSection : Theme.fontHeading
        text: Presentation.entryState(root.tile, Locale.ShortFormat, Locale.LongFormat)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceS
        ActionFields {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            enabled: !!root.tile && root.tile.canAct
            live: true
            fields: root.spec.name ? [root.spec] : []
            values: root.fieldValues
            contextKey: root.identity
            onChanged: (name, value) => { root.draft = {[name]: value}; }
        }
        ActionButton {
            Layout.alignment: Qt.AlignBottom
            compact: true
            primary: true
            text: qsTr("Apply")
            enabled: !!root.tile?.canAct && root.draft[root.spec.name] !== undefined
            onClicked: root.tile.run(root.tile.descriptor, root.draft)
        }
    }
}
