pragma ComponentBehavior: Bound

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
    readonly property var backend: backendManager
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
    property var optionDocument: null
    property bool removing: false
    property string saveTicket: ""
    property string afterEncoding: ""
    property string afterValidation: ""
    readonly property bool saving: !!saveTicket || afterValidation === "save"
    property bool reviewing: false
    property bool browsing: false
    property var origin: null
    property var cardHint: null
    property string fetched: ""
    property string fetchedHome: ""
    property string importWarnings: ""
    readonly property string importNote: {
        // Either side may still be parsing. Compare the reviewed draft, including
        // later YAML edits, only when the result matches the current text.
        if (!origin || mode !== "dashboard" || validation.source !== textInput.text) return importWarnings;
        const oldTabs = board?.dashboardData?.document?.views;
        const newTabs = (visual && optionDocument ? optionDocument : validation.result?.document)?.views;
        if (!oldTabs || !newTabs) return importWarnings;
        const before = new Set(Array.from(oldTabs, row => JSON.stringify(row)));
        const kept = newTabs.filter(row => before.has(JSON.stringify(row))).length;
        const summary = qsTr("%1 → %2 tabs, %3 new or changed.").arg(oldTabs.length).arg(newTabs.length).arg(newTabs.length - kept);
        return importWarnings ? summary + " " + importWarnings : summary;
    }
    readonly property bool inView: mode === "append" || mode === "edit"
    readonly property bool homeLocked: inView || !!origin
    readonly property bool isDashboard: !!parsed?.document?.views
    readonly property bool newProfile: isDashboard && mode === "import"
    readonly property var homes: dialog.backend.homeAssistant.installations
    readonly property var sections: Editor.sectionNames(Editor.view(dashboard, viewIndex))
    readonly property var fieldLabels: ({type: qsTr("Card type"), title: qsTr("Title"), name: qsTr("Name"),
        entity: qsTr("Entity ID"), icon: qsTr("Icon"), heading: qsTr("Heading"), content: qsTr("Content")})

    function begin(action, id, location) {
        if (visible) return;
        mode = action === "remote" ? "import" : action;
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
        home = settings?.display ? settings.display.installationId || "" : dialog.backend.homeAssistant.defaultInstallationId;
        dashboard = inView && board.dashboardData ? board.dashboardData.document : null;
        sectionChoice.currentIndex = 0;
        nameInput.text = "";
        pathInput.text = typeof settings?.dashboardPath === "string" ? settings.dashboardPath : "";
        textInput.text = mode === "edit" ? dialog.backend.lovelaceYaml(Editor.itemAt(dashboard, path) || {})
            : mode === "append" ? "" : original;
        textInput.cursorPosition = 0;
        copied = false;
        check();
        browsing = action === "remote";
        open();
        if (browsing) return;
        if (mode === "edit" && !error) showForm();
        else textInput.forceActiveFocus();
    }
    function suggestName(title) {
        const base = dialog.backend.sanitizeProfileName((title || "Lovelace").slice(0, 80));
        const names = dialog.backend.listProfiles().map(name => name.toLowerCase());
        let suggestion = base;
        for (let n = 2; names.includes(suggestion.toLowerCase()); ++n) suggestion = base + " " + n;
        nameInput.text = suggestion;
    }
    function acceptImport(yaml, installation, title, source, warnings) {
        const previous = mode === "dashboard" ? board.dashboardSettings : null;
        pathInput.text = Editor.importLinkBase(pathInput.text, source, origin || previous?.dashboardSource,
            installation === (origin ? home : previous?.display?.installationId));
        origin = source;
        fetched = yaml;
        fetchedHome = installation;
        importWarnings = Array.from(warnings).join(" ");
        home = installation;
        if (mode === "import") suggestName(title);
        textInput.text = yaml;
        textInput.cursorPosition = 0;
        check();
        browsing = false;
        textInput.forceActiveFocus();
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
            suggestName(title);
        }
        return !error;
    }
    function showForm() {
        if (!check()) {
            if (validation.busy) afterValidation = "form";
            return;
        }
        edits = {};
        optionDocument = null;
        visual = true;
    }
    function showYaml(next = "yaml") {
        if (saveTicket) return false;
        if (!visual) return true;
        if (options.fields && !options.fields.commit()) return false;
        if (optionDocument || Object.keys(edits).length) {
            const doc = Object.assign({}, optionDocument || parsed.document);
            for (const key of Object.keys(edits)) {
                if (edits[key].length) doc[key] = edits[key];
                else delete doc[key];
            }
            // A full visual draft can be hundreds of KB before encoding.
            // Only resume this exact operation when its validated YAML arrives.
            if (textInput.text.length > 8192) {
                afterEncoding = next;
                saveTicket = dialog.backend.encodeLovelaceAsync(doc);
                return false;
            }
            const yaml = dialog.backend.lovelaceYaml(doc);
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
        if (saving) return false;
        if (!remove && (!showYaml("save") || !check())) {
            if (saveTicket) return true;
            // A visual edit can produce a new YAML document above the
            // synchronous parse limit. Complete this Save on its reply.
            if (visual || !validation.busy) return false;
            afterValidation = "save";
            return true;
        }
        let yaml = textInput.text;
        if (inView) {
            const next = Editor.change(dashboard, path, remove ? null : parsed.document,
                                       viewIndex, Math.max(0, sectionChoice.currentIndex));
            if (next && (original.length > 8192 || yaml.length > 8192)) {
                // Revalidate the encoded text on the worker before handing it
                // to the board. The board still checks profile and source.
                saveTicket = dialog.backend.encodeLovelaceAsync(next);
                return true;
            }
            yaml = next ? dialog.backend.lovelaceYaml(next) : "";
            if (!yaml) {
                error = qsTr("Cannot apply that card here. Check the view and its layout in dashboard YAML.");
                return false;
            }
        }
        return finishSave(yaml);
    }
    Connections {
        target: dialog.backend
        function onLovelaceParsed(id, result) {
            if (!dialog.saveTicket || dialog.saveTicket !== id) return;
            const action = dialog.afterEncoding;
            dialog.afterEncoding = "";
            dialog.saveTicket = "";
            if (!dialog.visible) return;
            if (result.error || !result.yaml) {
                dialog.error = result.error || qsTr("Cannot save this dashboard. Check the card layout.");
                return;
            }
            if (!action) {
                dialog.finishSave(result.yaml);
                return;
            }
            dialog.visual = false;
            dialog.edits = {};
            dialog.optionDocument = null;
            textInput.text = result.yaml;
            if (!dialog.check()) return;
            if (action === "save") dialog.apply(false);
            else if (action === "copy") dialog.copyYaml();
        }
    }
    function finishSave(yaml) {
        if (origin && home !== fetchedHome) {
            error = qsTr("The source home changed. Choose the dashboard again before saving.");
            return false;
        }
        error = board.saveLovelace(profile, mode, widgetId, original, yaml, home, nameInput.text, pathInput.text, path, origin);
        if (error) return false;
        close();
        return true;
    }
    property bool copied: false
    LovelaceSource {
        id: validation
        onSettled: {
            const action = dialog.afterValidation;
            dialog.afterValidation = "";
            if (!dialog.visible || source !== textInput.text || !dialog.check()) return;
            if (action === "save") dialog.apply(false);
            else if (action === "form") dialog.showForm();
        }
    }
    function copyYaml() {
        // Copy the freshly encoded text even when its preview is still loading.
        if (!showYaml("copy") && (visual || !validation.busy)) return;
        textInput.selectAll();
        textInput.copy();
        textInput.deselect();
        copied = true;
    }
    function cancelSave() {
        afterEncoding = "";
        afterValidation = "";
        if (saveTicket && dialog.backend)
            dialog.backend.cancelLovelaceYaml(saveTicket);
        saveTicket = "";
    }
    onAboutToHide: { browsing = false; cancelSave(); }
    Component.onDestruction: cancelSave()
    onClosed: {
        debounce.stop();
        visual = false;
        parsed = null;
        optionDocument = null;
        dashboard = null;
        original = "";
        origin = null;
        cardHint = null;
        fetched = "";
        fetchedHome = "";
        importWarnings = "";
        validation.source = "";
        textInput.clear();
        edits = {};
    }
    Timer { id: debounce; interval: 380; onTriggered: dialog.check() }
    EntityBrowserDialog {
        id: browser
        bridge: dialog.backend.homeAssistant
        heading: qsTr("Choose a Home Assistant entity")
        initialInstallation: dialog.home
        onChosen: (installation, row) => {
            if (dialog.homeLocked && installation.id !== dialog.home) {
                dialog.error = qsTr("Choose an entity from this dashboard’s home.");
            } else {
                dialog.home = installation.id;
                dialog.edits = Object.assign({}, dialog.edits, {entity: row.entity_id});
                dialog.error = "";
            }
            browser.close();
        }
    }
    contentItem: Item {
        Loader {
            anchors.fill: parent
            active: dialog.browsing && dialog.visible
            sourceComponent: DashboardImport {
                bridge: dialog.backend.homeAssistant
                backend: dialog.backend
                initialHome: dialog.home
                refreshing: dialog.mode === "dashboard"
                allowCard: !refreshing && !dialog.board.isDashboard
                previous: dialog.origin || (refreshing && dialog.home === dialog.board.dashboardSettings.display?.installationId
                    ? dialog.board.dashboardSettings.dashboardSource : null)
                previousCard: dialog.cardHint
                onCanceled: dialog.browsing = false
                onPrepared: (yaml, home, title, origin, warnings, hint) => {
                    dialog.cardHint = hint;
                    dialog.acceptImport(yaml, home, title, origin, warnings);
                }
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        visible: !dialog.browsing
        spacing: Theme.spaceM
        RowLayout {
            enabled: !dialog.saving
            Glyph { name: "dashboard"; ink: Theme.accent }
            PanelLabel {
                Layout.fillWidth: true
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
                color: Theme.ink
                text: dialog.origin ? (dialog.mode === "dashboard" ? qsTr("Review changes") : qsTr("Review import"))
                    : dialog.mode === "import" ? qsTr("Import Lovelace YAML")
                    : dialog.mode === "dashboard" ? qsTr("Edit dashboard")
                    : dialog.mode === "append" ? qsTr("Add card to this view") : qsTr("Edit Lovelace card")
            }
            QuietButton {
                objectName: "lovelaceFromHome"
                visible: dialog.mode === "import" || dialog.mode === "dashboard"
                enabled: !dialog.visual && textInput.text === (dialog.fetched || dialog.original)
                text: dialog.origin ? qsTr("Change selection")
                    : dialog.mode === "dashboard" ? qsTr("Refresh from HA") : qsTr("From Home Assistant")
                ToolTip.text: enabled ? "" : qsTr("Finish editing or reopen the editor before choosing another source.")
                onClicked: dialog.browsing = true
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
            enabled: !dialog.saving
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
                enabled: !dialog.homeLocked
                Accessible.name: qsTr("Home Assistant installation")
                onActivated: index => dialog.home = dialog.homes[index].id
            }
            PanelLabel { visible: dialog.newProfile; text: qsTr("New profile") }
            InputField {
                id: nameInput
                objectName: "lovelaceProfileName"
                visible: dialog.newProfile
                Layout.fillWidth: true
                maximumLength: dialog.backend.maximumProfileNameLength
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
            enabled: !dialog.saving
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
                : dialog.origin && dialog.mode === "dashboard" ? qsTr("Saving replaces the local dashboard and keeps the previous version in Profiles. Review controls before approving.")
                : dialog.origin ? qsTr("Review this local copy and its controls before saving. You can edit the YAML here. Your Home Assistant dashboard stays unchanged.")
                : dialog.reviewing && dialog.inView ? qsTr("Editing a card keeps controls disabled. Review the whole dashboard to approve it.")
                : dialog.reviewing ? qsTr("Review the entire YAML and selected home. Saving enables permitted controls.")
                : dialog.inView ? qsTr("This edits a local copy. Other cards are kept. Saving reformats the dashboard YAML.")
                : dialog.mode === "import" ? qsTr("Paste a raw dashboard to create a profile, or one card to add it to the grid. Your Home Assistant dashboard stays unchanged.")
                : qsTr("Copy YAML to use it in Home Assistant. Visual edits preserve other options and reformat the YAML.")
            color: dialog.reviewing ? Theme.warning : Theme.secondary
        }
        RowLayout {
            enabled: !dialog.saving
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
                        dialog.afterValidation = "";
                        dialog.copied = false;
                        dialog.removing = false;
                        if (dialog.visible && !dialog.visual) {
                            if (validation.source !== text && (validation.busy || text.length > 8192 || validation.source.length > 8192)) {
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
                    Loader {
                        id: options
                        readonly property CardOptions fields: item as CardOptions
                        Layout.fillWidth: true
                        active: dialog.visual && !!dialog.parsed?.document
                        sourceComponent: CardOptions {
                            document: dialog.optionDocument || dialog.parsed?.document || ({})
                            skip: Editor.fields(dialog.parsed?.document)
                            cardType: dialog.edits.type ?? dialog.parsed?.document?.type ?? ""
                            onEdited: updated => {
                                dialog.optionDocument = updated;
                                dialog.copied = false;
                                dialog.error = "";
                            }
                        }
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
                    text: preview.status === Loader.Loading ? qsTr("Preparing layout preview…")
                        : qsTr("Layout preview · controls disabled")
                }
                Loader {
                    id: preview
                    objectName: "lovelacePreview"
                    anchors.fill: parent
                    anchors.margins: Theme.spaceM
                    anchors.topMargin: previewTitle.height + Theme.spaceM * 2
                    // Do not force a pending preview to finish synchronously
                    // when the next draft is short or the dialog closes.
                    asynchronous: true
                    active: !!parent?.visible && !!dialog.parsed && !dialog.parsed.error
                    visible: status === Loader.Ready
                    readonly property var config: dialog.visual
                        ? Object.assign({}, dialog.optionDocument || dialog.parsed?.document, dialog.edits) : dialog.parsed?.document || ({})
                    sourceComponent: dialog.isDashboard ? dashboardPreview : cardPreview
                }
                Component {
                    id: dashboardPreview
                    LovelaceDashboard {
                        document: preview.config
                        expandedViews: dialog.visual && dialog.optionDocument ? null : dialog.parsed?.expandedViews || null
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
            text: dialog.afterEncoding ? qsTr("Preparing YAML…")
                : dialog.saveTicket ? qsTr("Saving dashboard…") : validation.busy ? qsTr("Checking dashboard…")
                : dialog.error || [dialog.importNote, dialog.parsed?.warnings?.join(" ")].filter(Boolean).join(" ")
        }
        RowLayout {
            QuietButton {
                enabled: !dialog.saving
                visible: dialog.mode === "edit" && dialog.path[dialog.path.length - 2] === "cards"
                text: dialog.removing ? qsTr("Confirm removal") : qsTr("Remove card")
                onClicked: {
                    if (dialog.removing) dialog.apply(true);
                    else dialog.removing = true;
                }
            }
            QuietButton {
                enabled: !dialog.saving
                visible: !textInput.text && dialog.mode !== "dashboard"
                text: qsTr("Start with a tile")
                onClicked: { textInput.text = "type: tile\nentity: light.kitchen\n"; dialog.showForm(); }
            }
            Item { Layout.fillWidth: true }
            QuietButton { objectName: "lovelaceCancel"; text: qsTr("Cancel"); onClicked: dialog.close() }
            ActionButton {
                objectName: "lovelaceApply"
                primary: true
                enabled: !dialog.saving && !validation.busy && (textInput.text.length <= 8192 || !!dialog.parsed)
                    && !!textInput.text.trim() && (!dialog.home || site.currentIndex >= 0)
                text: dialog.newProfile ? qsTr("Create profile")
                    : dialog.mode === "import" || dialog.mode === "append" ? qsTr("Add card")
                    : dialog.origin ? qsTr("Back up and replace")
                    : !dialog.home || (dialog.reviewing && dialog.inView) ? qsTr("Save draft")
                    : dialog.reviewing ? qsTr("Approve and save") : qsTr("Save changes")
                onClicked: dialog.apply(false)
            }
        }
    }
}
