import QtQuick
import QtQuick.Layouts
import "controls"
import "widgets/homeassistant"
import "TemplateFields.js" as Templates

ColumnLayout {
    id: editor
    required property var board
    readonly property var widget: board.selectedWidget
    readonly property var bridge: backendManager.homeAssistant
    readonly property var options: Templates.fields(widget?.kind || "")
    readonly property string field: options[selector.currentIndex] || "name"
    readonly property var settings: widget?.settings || ({})
    readonly property var homes: bridge?.installations || []
    // Never prefill the live template preview with a filename.
    readonly property var sourceValue: field === "name"
        ? (Templates.literalTitle(widget?.kind, settings) ? "" : widget?.title) : settings[field]
    property bool expanded: false
    property string draft: ""
    property string previewSource: ""
    function resetDraft() {
        draft = String(sourceValue ?? "");
        previewSource = draft;
    }
    onSourceValueChanged: resetDraft()
    onFieldChanged: resetDraft()
    onWidgetChanged: if (!input.activeFocus) resetDraft()
    ActionButton {
        objectName: "openWidgetTemplates"
        text: qsTr("Widget templates")
        checked: editor.expanded
        onClicked: { editor.expanded = !editor.expanded; editor.resetDraft(); }
    }
    ColumnLayout {
        visible: editor.expanded
        Layout.fillWidth: true
        PanelLabel { text: qsTr("Template home") }
        ChoiceBox {
            objectName: "desktopTemplateInstallation"
            Layout.fillWidth: true
            model: [qsTr("Use widget home or default"), ...editor.homes.map(h => h.displayName)]
            currentIndex: editor.homes.findIndex(h => h.id === editor.settings.templateHome?.installationId) + 1
            onActivated: index => {
                const h = editor.homes[index - 1];
                editor.board.patchWidgetSettings(editor.widget.idKey, {templateHome: h ? {installationId:h.id, installationName:h.name} : undefined});
            }
        }
        PanelLabel { text: qsTr("Widget field") }
        ChoiceBox {
            id: selector
            objectName: "templateField"
            Layout.fillWidth: true
            model: editor.options.map(key => ({name:qsTr("Title"), caption:qsTr("Caption"), icon:qsTr("Icon"),
                iconColor:qsTr("Icon colour"), visible:qsTr("Visibility"), label:qsTr("Marker label"),
                decimals:qsTr("Decimal places"), gaugeMin:qsTr("Gauge minimum"), gaugeMax:qsTr("Gauge maximum"),
                warningThreshold:qsTr("Warning threshold")})[key])
        }
        InputField {
            id: input
            objectName: "widgetTemplateSource"
            Layout.fillWidth: true
            text: editor.draft
            maximumLength: 1024
            placeholderText: "{{ states('sensor.temperature') }}"
            Accessible.name: qsTr("Template or literal value")
            onTextEdited: { editor.draft = text; debounce.restart(); }
        }
        Timer { id: debounce; interval: 300; onTriggered: editor.previewSource = editor.draft }
        WidgetTemplateValue {
            id: preview
            source: editor.previewSource
            bridge: editor.bridge
            homeId: Templates.home(editor.settings, bridge?.defaultInstallationId)
            field: editor.field
            enabledForWidget: editor.visible && editor.expanded
        }
        PanelLabel {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            objectName: "widgetTemplatePreview"
            visible: Templates.expression(editor.previewSource)
            text: preview.problem || qsTr("Preview · %1").arg(String(preview.value ?? ""))
            wrapMode: Text.Wrap
        }
        ActionButton {
            text: qsTr("Apply field")
            objectName: "applyWidgetTemplate"
            enabled: !!editor.widget && (editor.field !== "name" || editor.draft.trim().length > 0)
                && (editor.draft === "" || Templates.expression(editor.draft)
                                       || Templates.convert(editor.field, editor.draft) !== undefined)
            onClicked: {
                if (editor.field === "name") editor.board.updateWidgetTitle(editor.widget.idKey, editor.draft);
                else {
                    const change = {};
                    change[editor.field] = editor.draft === "" ? undefined : Templates.expression(editor.draft)
                        ? editor.draft : Templates.convert(editor.field, editor.draft);
                    editor.board.patchWidgetSettings(editor.widget.idKey, change);
                }
            }
        }
    }
}
