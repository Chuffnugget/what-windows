import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"
import "Editor.js" as Editor

GridPopup {
    id: dialog
    objectName: "lovelaceEditor"
    required property var board
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(1040, parent ? parent.width - 32 : 1040)
    height: Math.min(740, parent ? parent.height - 32 : 740)
    padding: Theme.spaceL
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    background: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.surface
        border.color: Theme.outline
    }

    property string mode: ""
    property string profile: ""
    property string widgetId: ""
    property string original: ""
    property string home: ""
    property var path: []
    property var dashboard: null
    property int viewIndex: 0
    property string error: ""
    property var parsed: null
    property bool visual: false
    property var edits: ({})
    property bool removing: false
    property string saveTicket: ""
    property bool reviewing: false
    readonly property bool inView: mode === "append" || mode === "edit"
    readonly property bool isDashboard: !!parsed?.document?.views
    readonly property bool newProfile: isDashboard && mode === "import"
    readonly property var homes: backendManager.homeAssistant.installations
    readonly property var sections: Editor.sectionNames(Editor.view(dashboard, viewIndex))
    readonly property var fieldLabels: ({type: qsTr("Card type"), title: qsTr("Title"), name: qsTr("Name"),
        entity: qsTr("Entity ID"), icon: qsTr("Icon"), heading: qsTr("Heading"), content: qsTr("Content")})

    function begin(action, id, location) {
        if (visible) return;
        mode = action;
        profile = board._activeProfileName;
        widgetId = id;
        path = Array.from(location);
        // More than one page can be visible at once. A pencil belongs to its
        // card's original view, even when another page is closer to the centre.
        viewIndex = mode === "edit" && path[0] === "views" ? path[1] : Math.max(0, board.dashboardView);
        visual = false;
        edits = {};
        removing = false;
        const settings = mode === "import" ? null : board.lovelaceSettings(id);
        original = settings?.lovelaceYaml || "";
        reviewing = !!settings?.display?.reviewRequired;
        home = settings?.display ? settings.display.installationId || "" : backendManager.homeAssistant.defaultInstallationId;
        dashboard = inView && board.dashboardData ? board.dashboardData.document : null;
        sectionChoice.currentIndex = 0;
        nameInput.text = "";
        pathInput.text = typeof settings?.dashboardPath === "string" ? settings.dashboardPath : "";
        textInput.text = mode === "edit" ? backendManager.lovelaceYaml(Editor.itemAt(dashboard, path) || {})
            : mode === "append" ? "" : original;
        textInput.cursorPosition = 0;
        copied = false;
        check();
        open();
        if (mode === "edit" && !error) showForm();
        else textInput.forceActiveFocus();
    }
    function check() {
        debounce.stop();
        const yaml = textInput.text;
        validation.source = yaml.trim() ? yaml : "";
        parsed = validation.result;
        error = parsed?.error || "";
        if (!parsed || error) return false;
        if (mode !== "import" && (mode === "dashboard") !== isDashboard)
            error = isDashboard ? qsTr("Paste one card here. Import whole dashboards from Profiles.")
                                : qsTr("A dashboard needs a views list.");
        if (newProfile && !nameInput.text) {
            const title = typeof parsed.document.title === "string" ? parsed.document.title.trim() : "";
            const base = backendManager.sanitizeProfileName((title || "Lovelace").slice(0, 80));
            const names = backendManager.listProfiles().map(name => name.toLowerCase());
            let suggestion = base;
            for (let n = 2; names.includes(suggestion.toLowerCase()); ++n) suggestion = base + " " + n;
            nameInput.text = suggestion;
        }
        if (!isDashboard && mode === "import" && board.isDashboard)
            error = qsTr("To add a card to the current dashboard, close this dialog and use + in the sidebar.");
        return !error;
    }
    function showForm() {
        if (!check()) return;
        edits = {};
        visual = true;
    }
    function showYaml() {
        if (!visual) return true;
        if (Object.keys(edits).length) {
            const doc = Editor.copy(parsed.document);
            for (const key of Object.keys(edits)) {
                if (edits[key].length) doc[key] = edits[key];
                else delete doc[key];
            }
            const yaml = backendManager.lovelaceYaml(doc);
            if (!yaml) {
                error = qsTr("Check the card type and required fields before continuing.");
                return false;
            }
            visual = false;
            textInput.text = yaml;
            edits = {};
            return check();
        }
        visual = false;
        return true;
    }
    function apply(remove) {
        if (saveTicket) return false;
        if (!remove && (!showYaml() || !check())) return false;
        let yaml = textInput.text;
        if (inView) {
            const next = Editor.change(dashboard, path, remove ? null : parsed.document,
                                       viewIndex, Math.max(0, sectionChoice.currentIndex));
            if (next && (original.length > 8192 || yaml.length > 8192)) {
                // Revalidate the encoded text on the worker before handing it
                // to the board. The board still checks profile and source.
                saveTicket = backendManager.encodeLovelaceAsync(next);
                return true;
            }
            yaml = next ? backendManager.lovelaceYaml(next) : "";
            if (!yaml) {
                error = qsTr("Cannot apply that card here. Check the view and its layout in dashboard YAML.");
                return false;
            }
        }
        return finishSave(yaml);
    }
    Connections {
        target: backendManager
        function onLovelaceParsed(id, result) {
            if (!dialog.saveTicket || dialog.saveTicket !== id) return;
            dialog.saveTicket = "";
            if (!dialog.visible) return;
            if (result.error || !result.yaml) {
                dialog.error = result.error || qsTr("Cannot save this dashboard. Check the card layout.");
                return;
            }
            dialog.finishSave(result.yaml);
        }
    }
    function finishSave(yaml) {
        error = board.saveLovelace(profile, mode, widgetId, original, yaml, home, nameInput.text, pathInput.text, path);
        if (error) return false;
        close();
        return true;
    }
    property bool copied: false
    LovelaceSource {
        id: validation
        onSettled: {
            if (dialog.visible && source === textInput.text) dialog.check();
        }
    }
    function copyYaml() {
        if (!showYaml()) return;
        textInput.selectAll();
        textInput.copy();
        textInput.deselect();
        copied = true;
    }
    function cancelSave() {
        if (saveTicket && typeof backendManager !== "undefined" && backendManager)
            backendManager.cancelLovelaceYaml(saveTicket);
        saveTicket = "";
    }
    onAboutToHide: cancelSave()
    Component.onDestruction: cancelSave()
    onClosed: {
        debounce.stop();
        visual = false;
        parsed = null;
        dashboard = null;
        original = "";
        validation.source = "";
        textInput.clear();
        edits = {};
    }
    Timer { id: debounce; interval: 380; onTriggered: dialog.check() }
    EntityBrowserDialog {
        id: browser
        bridge: backendManager.homeAssistant
        heading: qsTr("Choose a Home Assistant entity")
        initialInstallation: dialog.home
        onChosen: (installation, row) => {
            if (dialog.inView && installation.id !== dialog.home) {
                dialog.error = qsTr("Choose an entity from this dashboard’s home.");
            } else {
                dialog.home = installation.id;
                dialog.edits = Object.assign({}, dialog.edits, {entity: row.entity_id});
                dialog.error = "";
            }
            browser.close();
        }
    }
    contentItem: ColumnLayout {
        enabled: !dialog.saveTicket
        spacing: Theme.spaceM
        RowLayout {
            Glyph { name: "dashboard"; ink: Theme.accent }
            PanelLabel {
                Layout.fillWidth: true
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
                color: Theme.ink
                text: dialog.mode === "import" ? qsTr("Import Lovelace YAML")
                    : dialog.mode === "dashboard" ? qsTr("Edit dashboard")
                    : dialog.mode === "append" ? qsTr("Add card to this view") : qsTr("Edit Lovelace card")
            }
            QuietButton {
                objectName: "lovelaceToggleEditor"
                text: dialog.visual ? qsTr("YAML") : qsTr("Visual editor")
                enabled: dialog.visual || (!validation.busy && !!textInput.text.trim())
                onClicked: dialog.visual ? dialog.showYaml() : dialog.showForm()
            }
            QuietButton {
                objectName: "lovelaceCopy"
                text: dialog.copied ? qsTr("Copied") : qsTr("Copy YAML")
                enabled: !!textInput.text
                onClicked: dialog.copyYaml()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            PanelLabel { text: qsTr("Home") }
            ChoiceBox {
                id: site
                objectName: "lovelaceHome"
                Layout.fillWidth: true
                model: dialog.homes
                textRole: "displayName"
                currentIndex: dialog.homes.findIndex(item => item.id === dialog.home)
                displayText: currentIndex < 0 ? qsTr("Unassigned · offline") : currentText
                enabled: !dialog.inView
                Accessible.name: qsTr("Home Assistant installation")
                onActivated: index => dialog.home = dialog.homes[index].id
            }
            PanelLabel { visible: dialog.newProfile; text: qsTr("New profile") }
            InputField {
                id: nameInput
                objectName: "lovelaceProfileName"
                visible: dialog.newProfile
                Layout.fillWidth: true
                maximumLength: backendManager.maximumProfileNameLength
                Accessible.name: qsTr("New dashboard profile name")
            }
            ChoiceBox {
                id: sectionChoice
                visible: dialog.mode === "append" && dialog.sections.length > 0
                Layout.fillWidth: true
                model: dialog.sections
                Accessible.name: qsTr("Section")
            }
        }
        RowLayout {
            visible: dialog.isDashboard
            Layout.fillWidth: true
            PanelLabel { text: qsTr("Dashboard path") }
            InputField {
                id: pathInput
                objectName: "lovelaceDashboardPath"
                Layout.fillWidth: true
                placeholderText: "/" + Editor.dashboardPath("", dialog.parsed?.document)
                Accessible.name: qsTr("Dashboard path for view links")
                ToolTip.text: qsTr("For a link such as /dashboard-home/kitchen, enter /dashboard-home. This stays in WHAT.")
            }
        }
        PanelLabel {
            Layout.fillWidth: true
            text: !dialog.home ? qsTr("This draft stays offline until you choose a home and approve its controls.")
                : dialog.reviewing && dialog.inView ? qsTr("Editing a card keeps controls disabled. Review the whole dashboard to approve it.")
                : dialog.reviewing ? qsTr("Review the entire YAML and selected home. Saving enables permitted controls.")
                : dialog.inView ? qsTr("This edits a local copy. Other cards are kept. Saving reformats the dashboard YAML.")
                : dialog.mode === "import" ? qsTr("Paste a raw dashboard to create a profile, or one card to add it to the grid. Your Home Assistant dashboard stays unchanged.")
                : qsTr("Copy YAML to use it in Home Assistant. Visual edits preserve other options and reformat the YAML.")
            color: dialog.reviewing ? Theme.warning : Theme.secondary
        }
        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: Theme.spaceM
            ScrollView {
                id: yamlScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 450
                visible: !dialog.visual
                clip: true
                TextArea {
                    id: textInput
                    objectName: "lovelaceYaml"
                    Accessible.name: qsTr("Lovelace YAML")
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.WrapAnywhere
                    selectByMouse: true
                    font.family: "Consolas"
                    font.pixelSize: Theme.fontBody
                    color: Theme.ink
                    selectionColor: Theme.selected
                    placeholderTextColor: Theme.muted
                    placeholderText: dialog.mode === "import" || dialog.mode === "dashboard"
                        ? "views:\n  - title: Home\n    cards:\n      - type: tile\n        entity: light.kitchen"
                        : "type: tile\nentity: light.kitchen"
                    padding: Theme.spaceM
                    background: Rectangle {
                        radius: Theme.cornerRadius
                        color: Theme.field
                        border.color: textInput.activeFocus ? Theme.accent : Theme.outline
                    }
                    onTextChanged: {
                        dialog.copied = false;
                        dialog.removing = false;
                        if (dialog.visible && !dialog.visual) {
                            if (validation.source !== text && (validation.busy || text.length > 8192)) {
                                validation.source = "";
                                dialog.parsed = null;
                                dialog.error = "";
                            }
                            debounce.restart();
                        }
                    }
                }
            }
            WidgetScroll {
                id: formScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 450
                visible: dialog.visual
                ColumnLayout {
                    width: formScroll.availableWidth - 12
                    spacing: Theme.spaceM
                    Repeater {
                        model: dialog.visual ? Editor.fields(dialog.parsed?.document) : []
                        delegate: ColumnLayout {
                            required property string modelData
                            id: field
                            Layout.fillWidth: true
                            PanelLabel { text: dialog.fieldLabels[field.modelData] }
                            RowLayout {
                                InputField {
                                    id: input
                                    Layout.fillWidth: true
                                    objectName: "lovelaceField-" + field.modelData
                                    Accessible.name: dialog.fieldLabels[field.modelData]
                                    text: dialog.edits[field.modelData] ?? dialog.parsed?.document[field.modelData] ?? ""
                                    onTextEdited: {
                                        const next = Object.assign({}, dialog.edits);
                                        next[field.modelData] = text;
                                        dialog.edits = next;
                                        dialog.copied = false;
                                        dialog.error = "";
                                    }
                                }
                                QuietButton {
                                    visible: field.modelData === "entity"
                                    text: qsTr("Browse")
                                    onClicked: browser.open()
                                }
                            }
                        }
                    }
                    PanelLabel {
                        Layout.fillWidth: true
                        text: dialog.isDashboard ? qsTr("Use Edit on the dashboard to change individual cards.")
                            : qsTr("Use YAML for layout, features and actions.")
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 420
                visible: dialog.width >= 860
                radius: Theme.cornerRadius
                color: Theme.canvas
                clip: true
                PanelLabel {
                    id: previewTitle
                    x: Theme.spaceM
                    y: Theme.spaceM
                    text: qsTr("Layout preview · controls disabled")
                }
                Loader {
                    id: preview
                    anchors.fill: parent
                    anchors.margins: Theme.spaceM
                    anchors.topMargin: previewTitle.height + Theme.spaceM * 2
                    active: visible && !!dialog.parsed && !dialog.parsed.error
                    readonly property var config: dialog.visual
                        ? Object.assign({}, dialog.parsed?.document, dialog.edits) : dialog.parsed?.document || ({})
                    sourceComponent: dialog.isDashboard ? dashboardPreview : cardPreview
                }
                Component {
                    id: dashboardPreview
                    LovelaceDashboard {
                        document: preview.config
                        expandedViews: dialog.parsed?.expandedViews || null
                        dashboardPath: pathInput.text
                        board: null
                        installationId: dialog.home
                        live: false
                        reviewRequired: true
                    }
                }
                Component {
                    id: cardPreview
                    WidgetScroll {
                        id: cardScroll
                        LovelaceCard {
                            width: cardScroll.availableWidth
                            card: preview.config
                            installationId: dialog.home
                            board: null
                            live: false
                            reviewRequired: true
                        }
                    }
                }
            }
        }
        PanelLabel {
            Layout.fillWidth: true
            visible: !!text
            color: dialog.error ? Theme.error : Theme.warning
            maximumLineCount: 3
            elide: Text.ElideRight
            text: dialog.saveTicket ? qsTr("Saving dashboard…") : validation.busy ? qsTr("Checking dashboard…") : dialog.error || dialog.parsed?.warnings?.join(" ") || ""
        }
        RowLayout {
            QuietButton {
                visible: dialog.mode === "edit" && dialog.path[dialog.path.length - 2] === "cards"
                text: dialog.removing ? qsTr("Confirm removal") : qsTr("Remove card")
                onClicked: {
                    if (dialog.removing) dialog.apply(true);
                    else dialog.removing = true;
                }
            }
            QuietButton {
                visible: !textInput.text && dialog.mode !== "dashboard"
                text: qsTr("Start with a tile")
                onClicked: { textInput.text = "type: tile\nentity: light.kitchen\n"; dialog.showForm(); }
            }
            Item { Layout.fillWidth: true }
            QuietButton { text: qsTr("Cancel"); onClicked: dialog.close() }
            ActionButton {
                objectName: "lovelaceApply"
                primary: true
                enabled: !validation.busy && (textInput.text.length <= 8192 || !!dialog.parsed)
                    && !!textInput.text.trim() && (!dialog.home || site.currentIndex >= 0)
                text: dialog.newProfile ? qsTr("Create profile")
                    : dialog.mode === "import" || dialog.mode === "append" ? qsTr("Add card")
                    : !dialog.home || (dialog.reviewing && dialog.inView) ? qsTr("Save draft")
                    : dialog.reviewing ? qsTr("Approve and save") : qsTr("Save changes")
                onClicked: dialog.apply(false)
            }
        }
    }
}
