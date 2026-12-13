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
    readonly property bool hasDraft: Object.keys(draft).length > 0
    property var submittedDraft: null
    readonly property var spec: tile ? tile.primaryField : ({})
    readonly property var fieldValues: {
        if (!tile || !spec.name || Object.prototype.hasOwnProperty.call(draft, spec.name)) return draft;
        if (Bindings.secret(spec)) return {};
        const reported = Presentation.fieldValue(tile.actionRow || {}, spec.name);
        return reported == null ? {} : Bindings.actionInput(spec.name, reported);
    }
    readonly property string identity: tile ? tile.actionContext : ""
    onIdentityChanged: { submittedDraft = null; draft = ({}); }
    Connections {
        target: root.tile
        function onActionCompleted(ok) {
            if (ok && root.draft === root.submittedDraft) root.draft = ({});
            root.submittedDraft = null;
        }
    }
    spacing: Theme.spaceXs
    ReadingLabel {
        Layout.fillWidth: true
        visible: !root.tile?.editsDisplayedState || !root.spec.name || !["value", "date", "time", "datetime"].includes(root.spec.name)
        font.pixelSize: root.tile?.definition?.kind === "HaDate" ? Theme.fontSection : Theme.fontHeading
        text: Presentation.entryState(root.tile, Locale.ShortFormat, Locale.LongFormat)
    }
    RowLayout {
        visible: !!root.spec.name
        Layout.fillWidth: true
        spacing: Theme.spaceS
        ActionFields {
            objectName: "desktopNamedInputFields"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            enabled: !!root.tile && root.tile.canAct
            live: true
            fields: root.spec.name ? [root.spec] : []
            values: root.fieldValues
            contextKey: root.identity
            onChanged: (name, value) => {
                const allowsEmpty = name === "value" && !Bindings.secret(root.spec)
                    && !Number(root.spec.min_length || 0) && ["text.set_value", "input_text.set_value"].includes(root.tile.descriptor.id);
                root.draft = Bindings.actionInput(name, value === undefined && allowsEmpty ? "" : value);
            }
        }
        ActionButton {
            objectName: "desktopNamedInputApply"
            Layout.alignment: Qt.AlignBottom
            compact: true
            primary: true
            text: qsTr("Apply")
            enabled: !!root.tile?.canAct && Bindings.actionValue(root.draft, root.spec.name) !== undefined
            onClicked: {
                root.submittedDraft = root.draft;
                root.tile.run(root.tile.descriptor, root.draft);
            }
        }
    }
}
