import QtQuick
import QtQuick.Layouts
import "../../controls"
import "Bindings.js" as Bindings

ColumnLayout {
    id: editor
    objectName: lightsOnly ? "desktopLightInspector" : "desktopSingleEntityInspector"
    property var board: null
    property var widget: null
    readonly property string widgetId: widget ? widget.idKey : ""
    readonly property bool lightsOnly: !!widget && widget.kind === "HaLight"
    readonly property var settings: widget && widget.settings ? widget.settings : ({})
    readonly property var display: settings.display || ({})
    readonly property var oldAction: settings.action || ({})
    readonly property bool legacy: lightsOnly && Bindings.legacyLight(settings)
    property bool picking: false
    property bool editingLegacy: false

    onWidgetIdChanged: {
        picking = false;
        editingLegacy = false;
        Qt.callLater(pickerRequested, widgetId);
    }
    signal pickerRequested(targetId: string)
    onPickerRequested: targetId => {
        if (targetId && targetId === widgetId && !display.entityId && !oldAction.entityId)
            picking = true;
    }
    function setEntity(installation, row) {
        if (!board || !widgetId || board.exiting || board.selectedWidgetId !== widgetId) return;
        if (row && (!installation?.id || !row.entity_id || (lightsOnly && row.domain !== "light"))) return;
        const defaultTitle = board.definition(widget.kind).title;
        const rename = board.followsEntityName(widget.kind, widget.title, settings);
        const change = { display: row ? (lightsOnly ? Bindings.saved(installation, row)
                                                  : Bindings.automaticDisplay(installation, row)) : {} };
        if (Object.keys(oldAction).length) change.action = {};
        if (row && lightsOnly && !settings.icon) {
            const glyph = board.desktopIconForEntity(row);
            if (glyph) change.icon = glyph;
        }
        const initial = board.definition(widget.kind);
        if (row && widget.kind === "HaEntity" && !display.entityId && !oldAction.entityId
                && widget.width === initial.initialWidth && widget.height === initial.initialHeight)
            board.sizeSelected(widget.width, board.initialEntityHeight(row));
        board.patchWidgetSettings(widgetId, change);
        if (rename) board.updateWidgetTitle(widgetId, row ? row.name || row.entity_id : defaultTitle, true);
        picking = false;
        editingLegacy = false;
    }
    PanelLabel { Layout.fillWidth: true; color: Theme.ink; text: editor.lightsOnly ? qsTr("Light entity") : qsTr("Home Assistant entity") }
    PanelLabel {
        Layout.fillWidth: true
        text: editor.display.entityId ? [Bindings.homeLabel(backendManager.homeAssistant, editor.display), editor.display.entityId].filter(Boolean).join(" · ")
                                     : editor.lightsOnly ? qsTr("Choose a light from Home Assistant.") : qsTr("Choose an entity from Home Assistant.")
    }
    PanelLabel {
        visible: editor.legacy || !!editor.display.reviewRequired
        Layout.fillWidth: true
        color: editor.display.reviewRequired ? Theme.warning : Theme.secondary
        text: editor.display.reviewRequired ? qsTr("Choose the entity again to enable controls on this imported widget.")
              : qsTr("Choosing a light replaces this widget’s custom display and action settings.")
    }
    RowLayout {
        QuietButton {
            objectName: editor.lightsOnly ? "chooseDesktopLight" : "chooseDesktopEntity"
            text: editor.lightsOnly ? qsTr("Choose light") : qsTr("Choose entity")
            onClicked: editor.picking = true
        }
        QuietButton {
            text: qsTr("Clear")
            visible: !!editor.display.entityId || !!editor.oldAction.entityId
            onClicked: editor.setEntity(null, null)
        }
    }
    QuietButton {
        visible: editor.legacy
        text: editor.editingLegacy ? qsTr("Hide existing bindings") : qsTr("Edit existing bindings")
        onClicked: editor.editingLegacy = !editor.editingLegacy
    }
    Loader {
        Layout.fillWidth: true
        active: editor.legacy && editor.editingLegacy
        visible: active
        sourceComponent: EntityInspector { board: editor.board; widget: editor.widget }
    }
    EntityBrowserDialog {
        heading: editor.lightsOnly ? qsTr("Choose a light") : qsTr("Choose a Home Assistant entity")
        kind: editor.lightsOnly ? "light" : "all"
        bridge: backendManager.homeAssistant
        initialInstallation: editor.display.installationId || editor.oldAction.installationId || ""
        visible: editor.visible && editor.picking
        onClosed: editor.picking = false
        onChosen: (installation, row) => editor.setEntity(installation, row)
    }
}
