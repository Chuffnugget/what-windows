import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

GlassDialog {
    id: configurationImport

    required property var controller
    property string fullPreview: ""
    property string preferencesPreview: ""
    readonly property string selectedPreview: importPermissions.checked ? fullPreview : preferencesPreview
    function preview(text, preferences) {
        importPermissions.checked = false;
        fullPreview = text;
        preferencesPreview = preferences;
        open();
    }
    onClosed: {
        fullPreview = "";
        preferencesPreview = "";
    }

    objectName: "configurationImportDialog"
    title: "Review Configuration Import"
    modal: true
    anchors.centerIn: parent
    width: Math.min(740, configurationImport.parent.width - 40)
    height: Math.min(650, configurationImport.parent.height - 60)

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spaceM

        HintLabel {
            text: "Review what will be queued for the next start. Any listed Desktop profiles replace your whole collection, including dashboard bindings. WHAT saves a private local backup before applying the changes."
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        HintLabel {
            visible: configurationImport.controller.configurationImportPending === true
            text: "An import is already pending. Confirming this one will replace it."
            color: Theme.warning
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        DragScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            TextArea {
                id: importPreview

                objectName: "configurationImportText"
                text: configurationImport.selectedPreview
                placeholderText: "No preferences to restore. This file only contains settings that require your permission."
                readOnly: true
                selectByMouse: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                color: Theme.ink
                font.family: "Consolas"
                font.pixelSize: Theme.fontCaption

                background: Rectangle {
                    color: Theme.field
                }
            }
        }

        OptionCheckBox {
            id: importPermissions

            ToolTip.text: "Include module settings, collection permissions, sensor selections, sharing policies, controls and connection details."
            objectName: "configurationImportPermissions"
            text: "Also Restore Modules, Permissions, Shared Sensors and Connections"
        }

        HintLabel {
            text: importPermissions.checked
                ? "Imported connections start disabled. Re-enter MQTT credentials and review controls before reconnecting. Some sensors may be unavailable on a different PC."
                : "Your existing modules, controls, shared sensors and connection details will be kept. A saved default home can still select a matching home on this PC."
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        RowLayout {
            ActionButton {
                ToolTip.text: "Stage the reviewed configuration for import the next time WHAT starts."
                objectName: "configurationImportApply"
                enabled: configurationImport.selectedPreview.length > 0
                text: "Import on Next Start"
                primary: true

                onClicked: {
                    configurationImport.controller.stageConfiguration(importPermissions.checked);
                    configurationImport.close();
                }
            }

            ActionButton {
                ToolTip.text: "Close this dialog without confirming the pending action."
                text: "Cancel"
                onClicked: configurationImport.close()
            }
        }
    }
}
