pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../components"

ColumnLayout {
    id: wizard
    objectName: "wizardPage"
    required property var controller
    required property Item backdropSource
    property int step: 0
    property bool updatesOnly: false
    property bool skippedPairing: false
    property var features: []
    property string installationId: controller.defaultInstallationId
    readonly property bool blocksWebView: pairing.item?.blocksWebView === true
    readonly property var status: controller.info
    readonly property var titles: ["Connection", "Pairing", "Desktop", "Modules"]
    readonly property var prompts: ["How do you use Home Assistant?", "Pair this PC with your home",
                                    "Would you like WHAT Desktop?", "Choose your modules"]
    readonly property bool finalStep: step === 3
    readonly property Item draft: connection.status === Loader.Ready && connection.item?.dirty ? connection.item
        : modules.status === Loader.Ready ? (modules.item?.draft ?? null) : null
    property bool reviewDraft: false
    onDraftChanged: reviewDraft = false
    readonly property var homeState: controller.installationStatus[installationId] || {}
    readonly property var desktop: controller.desktop
    signal action(string name)
    signal notify(string message)
    signal leave(int destination)
    spacing: Theme.spaceM

    Component.onCompleted: {
        const state = controller.wizardState;
        updatesOnly = !state.firstRun && state.pending.length > 0;
        features = updatesOnly ? state.pending : state.available;
        step = updatesOnly ? 3 : 0;
    }

    function canLeave() {
        // Commit typed SpinBox values before checking for pending edits.
        wizard.forceActiveFocus();
        if (!draft) return true;
        reviewDraft = true;
        if (finalStep) {
            draft.collapsed = false;
            draft.reveal();
        }
        return false;
    }

    function fullSetup() {
        if (!canLeave()) return;
        features = controller.wizardState.available;
        updatesOnly = false;
        step = 0;
    }

    function finish(destination) {
        if (!canLeave()) return;
        controller.finishWizard();
        leave(destination);
    }

    function next() {
        wizard.forceActiveFocus();
        if (step === 0) {
            if (!connection.item.save()) return;
            skippedPairing = false;
        }
        if (finalStep) finish(0);
        else ++step;
    }

    onStepChanged: {
        wizard.forceActiveFocus();
        scroll.contentItem.contentY = 0;
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceM
        visible: !wizard.updatesOnly
        Repeater {
            model: wizard.titles
            delegate: ColumnLayout {
                required property int index
                required property string modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: Theme.spaceS
                HintLabel {
                    text: (parent.index + 1) + "   " + parent.modelData
                    color: parent.index === wizard.step ? Theme.ink : Theme.muted
                    font.weight: Font.DemiBold
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 3
                    color: parent.index <= wizard.step ? Theme.accent : Theme.outline
                    Behavior on color { ColorAnimation { duration: Theme.animationsEnabled ? 160 : 0 } }
                }
            }
        }
    }

    DragScrollView {
        id: scroll
        objectName: "wizardScroll"
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 0
        Layout.minimumWidth: 0
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical: WideScrollBar {
            x: scroll.width - width
            y: scroll.topPadding
            height: scroll.availableHeight
        }

        ColumnLayout {
            width: Math.max(1, scroll.availableWidth - Theme.scrollGutter)
            spacing: Theme.spaceM

            Label {
                text: wizard.updatesOnly ? "New in WHAT" : wizard.prompts[wizard.step]
                color: Theme.ink
                font.pixelSize: Theme.fontHeading
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            HintLabel {
                visible: wizard.finalStep
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: wizard.updatesOnly
                    ? qsTr("These features are new to this PC. Open a row to configure it. Use Apply or Save where shown, then Finish to dismiss these suggestions.")
                    : qsTr("Open a module to review its settings. Use Apply or Save where shown. Choose which readings to share in Sensors.")
            }

            GridLayout {
                id: introduction
                visible: wizard.step === 0 || wizard.step === 2
                Layout.fillWidth: true
                columns: width >= 680 ? 2 : 1
                columnSpacing: Theme.spaceXl
                rowSpacing: Theme.spaceL

                Loader {
                    id: connection
                    active: wizard.step === 0
                    visible: active
                    Layout.fillWidth: true
                    Layout.preferredWidth: 340
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignTop
                    sourceComponent: WizardConnection {
                        controller: wizard.controller
                        installationId: wizard.installationId
                        onHomeSelected: id => wizard.installationId = id
                        onReviewRequested: wizard.canLeave()
                        onSaved: id => wizard.installationId = id
                    }
                }

                ColumnLayout {
                    visible: wizard.step === 2
                    Layout.fillWidth: true
                    Layout.preferredWidth: 300
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.spaceM
                    HintLabel {
                        text: "Arrange controls, sensor history and documents on a zoomable grid. Drop a file or add a Home Assistant entity, then drag it where you want it."
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    OptionCheckBox {
                        objectName: "wizardDesktopEnabled"
                        text: "Enable WHAT Desktop"
                        checked: wizard.desktop.enabled
                        onClicked: wizard.desktop.setEnabledFromWizard(checked)
                    }
                    OptionCheckBox {
                        objectName: "wizardDesktopStartup"
                        enabled: wizard.desktop.enabled
                        text: "Open Desktop when WHAT starts"
                        checked: wizard.desktop.openOnStart
                        onClicked: wizard.desktop.openOnStart = checked
                    }
                    OptionCheckBox {
                        enabled: wizard.desktop.enabled
                        text: "Use a normal window"
                        checked: wizard.desktop.windowed
                        onClicked: wizard.desktop.windowed = checked
                    }
                    ChoiceBox {
                        visible: wizard.desktop.enabled && wizard.desktop.monitors.length > 1
                        Layout.fillWidth: true
                        model: wizard.desktop.monitors
                        textRole: "label"
                        valueRole: "id"
                        Accessible.name: "Desktop monitor"
                        currentIndex: wizard.desktop.monitors.findIndex(item => item.id === wizard.desktop.monitor)
                        onActivated: wizard.desktop.monitor = currentValue
                    }
                    ActionButton {
                        objectName: "wizardTryDesktop"
                        visible: wizard.desktop.enabled
                        text: "Try Desktop"
                        onClicked: wizard.desktop.open()
                    }
                }

                Loader {
                    id: preview
                    active: introduction.visible
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: 380
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredHeight: width * 0.59 + 44
                    sourceComponent: WizardFilm {
                        inViewport: introduction.y + preview.y + preview.height > scroll.contentItem.contentY
                            && introduction.y + preview.y < scroll.contentItem.contentY + scroll.availableHeight
                        desktop: wizard.step === 2
                        route: connection.item?.routeIndex ?? 0
                        mqtt: connection.item?.mqtt ?? false
                    }
                }
            }

            RowLayout {
                visible: wizard.step === 1
                Layout.fillWidth: true
                Rectangle {
                    width: 9; height: 9; radius: 5
                    color: wizard.homeState.connected ? Theme.accent : Theme.muted
                }
                HintLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: wizard.status.running ? wizard.homeState.status || "Waiting for Home Assistant" : "Sharing is stopped"
                    color: Theme.ink
                }
                ActionButton {
                    visible: !wizard.status.running
                    text: "Start sharing"
                    onClicked: wizard.controller.startService()
                }
            }

            Loader {
                id: pairing
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                active: wizard.step === 1
                visible: active
                sourceComponent: InstallationPairing {
                    controller: wizard.controller
                    backdropSource: wizard.backdropSource
                    chosenInstallationId: wizard.installationId
                    onSelectedInstallationIdChanged: if (selectedInstallationId) wizard.installationId = selectedInstallationId
                    onRenewCertificateRequested: wizard.action("certificate")
                    onNotification: message => wizard.notify(message)
                }
            }

            Loader {
                id: modules
                active: wizard.finalStep && wizard.features.length > 0
                visible: active
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                sourceComponent: WizardModules {
                    controller: wizard.controller
                    features: wizard.features.filter(key => key !== "desktop" || wizard.updatesOnly)
                    onAction: name => wizard.action(name)
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: wizard.reviewDraft && !!wizard.draft
        HintLabel {
            objectName: "wizardUnsaved"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.warning
            text: !wizard.draft ? "" : wizard.finalStep
                ? qsTr("%1 has unsaved changes. Save or apply them in the module, or discard them before continuing.").arg(wizard.draft.heading)
                : qsTr("Save this connection or discard your edits before switching homes or skipping setup.")
        }
        QuietButton {
            objectName: "wizardDiscard"
            text: qsTr("Discard edits")
            onClicked: if (wizard.draft) wizard.draft.discardRequested()
        }
    }

    HintLabel {
        Layout.fillWidth: true
        text: connection.item?.error ?? ""
        textFormat: Text.PlainText
        visible: !!text
        wrapMode: Text.WordWrap
        color: Theme.warning
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceS
        QuietButton {
            objectName: "wizardSkip"
            visible: !wizard.updatesOnly && wizard.step === 0
            text: "Skip setup"
            ToolTip.text: "Keep existing settings. You can open the Wizard again from the sidebar."
            onClicked: wizard.finish(0)
        }
        QuietButton {
            objectName: "wizardFullSetup"
            visible: wizard.updatesOnly
            text: "Full setup"
            onClicked: wizard.fullSetup()
        }
        QuietButton {
            objectName: "wizardBack"
            visible: !wizard.updatesOnly && wizard.step > 0
            text: "Back"
            onClicked: if (wizard.canLeave())
                wizard.step = wizard.step === 2 && wizard.skippedPairing ? 0 : wizard.step - 1
        }
        Item { Layout.fillWidth: true }
        QuietButton {
            objectName: "wizardNoConnection"
            visible: wizard.step === 0
            readonly property bool offline: wizard.controller.wizardState.firstRun && !wizard.status.running
            text: offline ? "Set up offline" : "Skip pairing"
            ToolTip.text: offline ? "Keep sharing off until you start it, even after a restart."
                : "Skip connection and pairing. Existing connections stay as they are."
            onClicked: {
                if (!wizard.canLeave()) return;
                // A pending or failed bind can already have persisted the
                // start request. Stop also invalidates late listen callbacks.
                if (offline) wizard.controller.stopService();
                wizard.skippedPairing = true;
                wizard.step = 2;
            }
        }
        ActionButton {
            objectName: "wizardSensors"
            visible: wizard.finalStep
            text: "Finish and choose sensors"
            onClicked: wizard.finish(1)
        }
        ActionButton {
            objectName: "wizardNext"
            text: wizard.step === 0 ? (connection.item?.startOnSave ? "Save and start sharing" : "Save connection")
                : wizard.finalStep ? "Finish" : "Next"
            primary: true
            onClicked: wizard.next()
        }
    }
}
