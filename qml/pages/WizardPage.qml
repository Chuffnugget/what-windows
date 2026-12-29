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
    property bool modulesVisited: false
    property var features: []
    // The connection editor resolves the default on entry. Keep its selection
    // stable if the default is later changed from Settings.
    property string installationId: ""
    readonly property bool blocksWebView: pairing.item?.blocksWebView === true
    readonly property var status: controller.info
    readonly property var titles: [qsTr("Connection"), qsTr("Pairing"), qsTr("Desktop"), qsTr("Modules"), qsTr("Sensors"), qsTr("Review")]
    readonly property var prompts: ["How do you use Home Assistant?", "Pair this PC with your home",
                                    qsTr("Build your desktop with widgets"), qsTr("Choose your modules"),
                                    qsTr("Recommended sensors"), qsTr("Review your setup")]
    readonly property bool finalStep: step === 5 || (updatesOnly && step === 4)
    readonly property bool moreModules: step === 3 && !!modules.item && !modules.item.last
    readonly property Item moduleDraft: modules.status === Loader.Ready ? (modules.item?.draft ?? null) : null
    readonly property Item draft: step === 3 && moduleDraft ? moduleDraft
        : connection.status === Loader.Ready && connection.item?.dirty ? connection.item : moduleDraft
    property bool reviewDraft: false
    onDraftChanged: reviewDraft = false
    // Keep the choice outside the step loader. It can differ from the home
    // being edited until the user explicitly selects or saves a connection.
    property string pairingChoice: ""
    readonly property string pairingHomeId: pairing.item?.selectedInstallationId || pairingChoice || installationId
    readonly property var homeState: controller.installationStatus[pairingHomeId] || {}
    readonly property var desktop: controller.desktop
    signal action(string name)
    signal pcSettingsRequested(string section)
    signal notify(string message)
    signal leave(int destination)
    spacing: Theme.spaceM

    function selectConnection(id) {
        pairingChoice = "";
        installationId = id;
    }

    function refreshReview() {
        if (!reviewLoader.item) return;
        reviewLoader.item.snapshot();
        controller.refreshWizardSuggestions();
    }

    Connections {
        target: wizard.controller
        function onInstallationConfigurationChanged() {
            if (wizard.pairingChoice && !wizard.controller.installationConfiguration.some(
                    home => home.id === wizard.pairingChoice))
                wizard.pairingChoice = "";
        }
    }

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
        step = draft === connection.item ? 0 : 3;
        reviewDraft = true;
        if (step === 3) {
            modules.item.showDraft(draft);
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

    function goTo(index) {
        // Tabs only navigate. Keep unfinished fields intact until an explicit
        // save or discard, even when the user jumps straight to Review.
        wizard.forceActiveFocus();
        reviewDraft = false;
        skippedPairing = false;
        step = index;
    }

    function next() {
        wizard.forceActiveFocus();
        if (step === 3) {
            if (modules.item?.draft) {
                canLeave();
                return;
            }
            if (moreModules) {
                modules.item.showStep(modules.item.index + 1);
                return;
            }
        }
        if (step === 0) {
            if (!connection.item.save()) return;
            skippedPairing = false;
        }
        if (finalStep) finish(0);
        else ++step;
    }

    function back() {
        if (step === 3 && modules.item?.index > 0)
            modules.item.showStep(modules.item.index - 1);
        else
            goTo(step === 2 && skippedPairing ? 0 : step - 1);
    }

    onStepChanged: {
        if (step === 3) modulesVisited = true;
        if (connection.item && !connection.item.stale) connection.item.error = "";
        wizard.forceActiveFocus();
        scroll.contentItem.contentY = 0;
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceM
        visible: !wizard.updatesOnly
        Repeater {
            model: wizard.titles
            delegate: Button {
                id: tab
                required property int index
                required property string modelData
                objectName: "wizardStep" + index
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                hoverEnabled: true
                text: modelData
                Accessible.name: text
                Accessible.selected: index === wizard.step
                onClicked: wizard.goTo(index)
                contentItem: HintLabel {
                    text: (tab.index + 1) + "   " + tab.text
                    color: tab.index === wizard.step || tab.hovered ? Theme.ink : Theme.muted
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    implicitHeight: 40
                    color: tab.hovered || tab.visualFocus ? Qt.alpha(Theme.accent, 0.10) : "transparent"
                    radius: 5
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 3
                        radius: 1.5
                        color: tab.index === wizard.step || tab.visualFocus ? Theme.accent : Theme.outline
                        Behavior on color { ColorAnimation { duration: Theme.animationsEnabled ? 160 : 0 } }
                    }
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
                text: wizard.updatesOnly && wizard.step === 3 ? qsTr("New in WHAT") : wizard.prompts[wizard.step]
                color: Theme.ink
                font.pixelSize: Theme.fontHeading
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            HintLabel {
                visible: wizard.step === 3
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: wizard.updatesOnly
                    ? qsTr("Review the new features on this PC. Turn on what you use and choose sensors next.")
                    : qsTr("Choose the software you use. Switch a module on or off below, or leave it as it is and move on. You can jump to any module.")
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
                    active: !wizard.updatesOnly
                    visible: wizard.step === 0
                    Layout.fillWidth: true
                    Layout.preferredWidth: 340
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignTop
                    sourceComponent: WizardConnection {
                        controller: wizard.controller
                        installationId: wizard.installationId
                        onHomeSelected: id => wizard.selectConnection(id)
                        onReviewRequested: wizard.canLeave()
                        onSaved: id => wizard.selectConnection(id)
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
                        text: qsTr("WHAT Desktop is a desktop system for Windows. Run it behind your apps or in its own window.")
                        font.pixelSize: Theme.fontSection
                        color: Theme.ink
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    HintLabel {
                        text: qsTr("One widget system brings together PC sensors, Home Assistant dashboards, cameras, shortcuts and documents. Drag a file onto the grid or use + to add a widget. Move and resize anything, then switch between saved layouts.")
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
                    Layout.preferredHeight: width * 0.59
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
                    Layout.preferredWidth: 9
                    Layout.preferredHeight: 9
                    radius: 5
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
                    chosenInstallationId: wizard.pairingChoice || wizard.installationId
                    onInstallationChosen: id => {
                        if (connection.item?.dirty) wizard.pairingChoice = id;
                        else wizard.selectConnection(id);
                    }
                    onRenewCertificateRequested: wizard.action("certificate")
                    onNotification: message => wizard.notify(message)
                }
            }

            Loader {
                id: reviewLoader
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                active: wizard.step === 5
                visible: active
                sourceComponent: WizardReview {
                    controller: wizard.controller
                    dirty: !!wizard.draft
                    onPcSettingsRequested: section => wizard.pcSettingsRequested(section)
                    onRequested: (index, homeId) => {
                        wizard.goTo(index);
                        if (!homeId || homeId === wizard.installationId) return;
                        if (connection.item?.dirty) wizard.canLeave();
                        else wizard.selectConnection(homeId);
                    }
                }
            }

            Loader {
                id: modules
                active: wizard.modulesVisited && wizard.features.length > 0
                visible: wizard.step === 3
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                sourceComponent: WizardModules {
                    controller: wizard.controller
                    selectedHome: wizard.installationId
                    features: wizard.features.filter(key => key !== "desktop" || wizard.updatesOnly)
                    onAction: name => wizard.action(name)
                    onNavigated: scroll.contentItem.contentY = 0
                }
            }
            Loader {
                active: wizard.step === 4
                visible: active
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                sourceComponent: WizardSensors {
                    controller: wizard.controller
                    features: wizard.features
                    onConfigure: key => {
                        wizard.goTo(3);
                        modules.item?.showStep(modules.item.steps.indexOf(key));
                    }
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
            text: !wizard.draft ? "" : wizard.step === 3
                ? qsTr("%1 has unsaved changes. Save or apply them in the module, or discard them before continuing.").arg(wizard.draft.heading)
                : qsTr("Save this connection or discard your edits before switching homes or finishing setup.")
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
        visible: wizard.step === 0 && !!text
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
            visible: wizard.updatesOnly ? wizard.step === 4 || modules.item?.index > 0 : wizard.step > 0
            text: "Back"
            onClicked: wizard.back()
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
        QuietButton {
            objectName: "wizardJumpSensors"
            visible: wizard.moreModules
            text: qsTr("Go to sensors")
            onClicked: wizard.goTo(4)
        }
        ActionButton {
            objectName: "wizardSensors"
            visible: wizard.finalStep
            text: qsTr("Finish and open Sensors")
            onClicked: wizard.finish(1)
        }
        ActionButton {
            objectName: "wizardNext"
            text: wizard.step === 0 ? (connection.item?.startOnSave ? "Save and start sharing" : "Save connection")
                : wizard.finalStep ? qsTr("Finish") : wizard.moreModules ? qsTr("Next module")
                : wizard.step === 3 ? qsTr("Choose sensors") : wizard.step === 4 ? qsTr("Review setup") : qsTr("Next")
            primary: true
            onClicked: wizard.next()
        }
    }
}
