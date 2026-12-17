import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

GlassDialog {
    id: entityCleanupDialog

    required property var controller
    required property string pcName
    property string reviewId: ""
    property string homeId: ""
    property string homeName: ""
    readonly property var cleanupState: controller.entityCleanup
    readonly property bool currentReview: !!reviewId && cleanupState.review === reviewId
    readonly property bool removing: currentReview && cleanupState.removing === true
    readonly property bool ready: currentReview && cleanupState.status === "preview" && cleanupState.count > 0
    readonly property int pages: ready ? cleanupState.pages : 0

    function startReview(id, name, disabledOnly = false) {
        if (!id)
            return;
        const accepted = controller.previewEntityCleanup(id, disabledOnly);
        if (!accepted)
            return;
        homeId = id;
        homeName = name;
        reviewId = accepted;
        disabledMode.checked = disabledOnly;
        consent.checked = false;
        if (!visible)
            open();
    }

    onAboutToHide: {
        controller.dismissEntityCleanup(reviewId);
        reviewId = "";
        consent.checked = false;
    }

    objectName: "entityCleanupDialog"
    title: qsTr("Review entity cleanup")
    modal: true
    focus: true
    closePolicy: removing ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    anchors.centerIn: parent
    width: Math.min(680, parent.width - 48)
    height: Math.min(610, parent.height - 40)

    contentItem: ColumnLayout {
        spacing: Theme.spaceS

        Label {
            objectName: "cleanupTarget"
            text: entityCleanupDialog.homeName + "  ·  " + entityCleanupDialog.pcName
            textFormat: Text.PlainText
            color: Theme.ink
            font.bold: true
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }

        OptionCheckBox {
            id: disabledMode
            objectName: "cleanupDisabledOnly"
            text: qsTr("Review disabled entities only")
            enabled: entityCleanupDialog.cleanupState.busy !== true
            onToggled: entityCleanupDialog.startReview(entityCleanupDialog.homeId, entityCleanupDialog.homeName, checked)
        }

        Label {
            objectName: "cleanupStatus"
            text: entityCleanupDialog.removing ? qsTr("Waiting for Home Assistant to confirm removal…")
                : entityCleanupDialog.currentReview ? entityCleanupDialog.cleanupState.message || "" : ""
            textFormat: Text.PlainText
            color: Theme.ink
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }

        DragScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: entityCleanupDialog.ready
            clip: true

            TextArea {
                objectName: "cleanupEntityList"
                text: entityCleanupDialog.ready ? entityCleanupDialog.cleanupState.entities : ""
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                color: Theme.ink
                onTextChanged: cursorPosition = 0
                background: Item {}
            }
        }

        Item {
            visible: !entityCleanupDialog.ready
            Layout.fillHeight: true
        }

        ChoiceBox {
            objectName: "cleanupPage"
            visible: entityCleanupDialog.pages > 1
            Layout.fillWidth: true
            model: {
                const count = entityCleanupDialog.pages;
                const labels = [];
                for (let i = 1; i <= count; ++i)
                    labels.push(qsTr("Page %1 of %2").arg(i).arg(count));
                return labels;
            }
            currentIndex: entityCleanupDialog.ready ? entityCleanupDialog.cleanupState.page : -1
            onActivated: index => {
                consent.checked = false;
                entityCleanupDialog.controller.requestCleanupPage(entityCleanupDialog.reviewId, index);
            }
        }

        HintLabel {
            text: qsTr("Check dashboards and automations for these IDs. Removal clears registrations and custom settings. Recorder history is kept.")
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }

        OptionCheckBox {
            id: consent
            objectName: "cleanupAllPagesConsent"
            visible: entityCleanupDialog.pages > 1
            text: qsTr("Include all %1 entities across %2 pages").arg(entityCleanupDialog.cleanupState.count || 0).arg(entityCleanupDialog.pages)
        }

        RowLayout {
            ActionButton {
                objectName: "closeEntityCleanup"
                text: qsTr("Close")
                enabled: !entityCleanupDialog.removing
                onClicked: if (enabled) entityCleanupDialog.close()
            }

            Item {
                Layout.fillWidth: true
            }

            ActionButton {
                text: qsTr("Refresh preview")
                enabled: entityCleanupDialog.cleanupState.busy !== true
                onClicked: entityCleanupDialog.startReview(entityCleanupDialog.homeId, entityCleanupDialog.homeName, disabledMode.checked)
            }

            ActionButton {
                objectName: "confirmEntityCleanup"
                text: entityCleanupDialog.ready ? qsTr("Remove %1").arg(entityCleanupDialog.cleanupState.count) : qsTr("Remove")
                enabled: entityCleanupDialog.ready && (entityCleanupDialog.pages === 1 || consent.checked)
                onClicked: {
                    if (enabled)
                        entityCleanupDialog.controller.confirmEntityCleanup(entityCleanupDialog.reviewId);
                }
            }
        }
    }
}
