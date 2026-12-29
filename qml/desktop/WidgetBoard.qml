// qml/WidgetBoard.qml
import QtQuick
import QtQuick.Controls.Basic
import "widgets"
import "contexts"
import "controls"
import "lovelace"
import "lovelace/Editor.js" as LovelaceEditorLogic
import "BoardLayout.js" as BoardLayout
import "widgets/homeassistant/Bindings.js" as EntityBindings
import "TemplateFields.js" as Templates

Item {
    id: board
    objectName: "widgetBoard"
    signal widgetLimitReached(string message)
    signal lovelaceRequested(string mode, string widgetId, var path)
    // A responsive profile uses one saved widget for backup and home remapping.
    // It never enters the freeform model or creates a second set of subscriptions.
    property var dashboardWidget: null
    readonly property bool isDashboard: dashboardWidget !== null
    readonly property var dashboardSettings: dashboardWidget?.settings || ({})
    LovelaceSource {
        id: dashboardReader
        source: board.isDashboard ? board.dashboardSettings.lovelaceYaml || "" : ""
        onSettled: if (!board._exitRunning && dashboardLoader.status !== Loader.Loading) board.profileTransitionRunning = false
    }
    readonly property var dashboardData: dashboardReader.result
    readonly property LovelaceDashboard activeDashboard: dashboardLoader.item as LovelaceDashboard
    readonly property bool dashboardLoading: isDashboard && (dashboardReader.busy || dashboardLoader.status === Loader.Loading
        || (dashboardLoader.hasViews && !dashboardLoader.active))
    // The first raw view may be hidden, restricted or a linked subview.
    // A destination exists only after the dashboard has resolved it.
    readonly property int dashboardView: activeDashboard?.view && !dashboardLoading ? activeDashboard.viewIndex : -1
    function openLovelace(mode, widgetId, path) {
        if (!profileReady || exiting || _applyingProfile || _exitRunning) return;
        if (dashboardLoading && (mode === "edit" || mode === "append")) return;
        if (isDashboard && (mode === "edit" || mode === "append") && (dashboardView < 0 || !dashboardData?.document?.views)) {
            mode = "dashboard";
            path = [];
        }
        ctx.close();
        closeWidgetContextMenu();
        inspectorOpen = false;
        lovelaceRequested(mode || (isDashboard ? "dashboard" : "import"), widgetId || "", path || []);
    }
    function lovelaceSettings(id) {
        if (!id) return dashboardSettings;
        const index = indexForWidgetId(id);
        if (index < 0) return null;
        const widget = cardsModel.get(index);
        return widget.kind === "HaLovelace" && !widget.removing ? widget.settings : null;
    }
    function replaceDashboard(profile, replacement) {
        if (backendManager.transferBusy) return qsTr("Wait for the profile transfer to finish before refreshing.");
        if (!flushAutoSave() || !backendManager.flushPendingWrites())
            return backendManager.lastError || qsTr("Could not save the existing profile. Refresh canceled.");
        const names = backendManager.listProfiles().map(name => name.toLowerCase());
        const base = profile.slice(0, backendManager.maximumProfileNameLength - 24) + " backup";
        let backup = base;
        for (let n = 2; names.includes(backup.toLowerCase()); ++n) backup = base + " " + n;
        const settings = captureProfileSettings();
        const widgets = getWidgetsSnapshot();
        // Write the old snapshot and then the replacement synchronously. A
        // failed write must never leave an autosave of the replacement queued.
        if (!backendManager.saveProfile(backup, {profile:{name:backup, version:1}, settings, widgets}))
            return backendManager.lastError || qsTr("Could not create a backup. Refresh canceled.");
        widgets[0] = replacement;
        if (!backendManager.saveProfile(profile, {profile:{name:profile, version:1}, settings, widgets}))
            return backendManager.lastError || qsTr("Could not refresh the profile. The backup is in Profiles.");
        return "";
    }
    function saveLovelace(profile, mode, id, original, yaml, installationId, newName, dashboardPath = "", editPath = [], origin = null) {
        if (!profileReady || exiting || _applyingProfile || _exitRunning ||
                profile !== _activeProfileName || profile !== currentProfileName())
            return qsTr("The profile changed. Reopen the editor and try again.");
        const site = backendManager.homeAssistant.installations.find(home => home.id === installationId);
        if (installationId && !site) return qsTr("Choose a paired Home Assistant installation.");
        if (origin && (!site?.connected || !site.dashboardImport))
            return qsTr("Dashboard access changed. Reconnect and check this PC’s import permission before saving.");
        const settings = {lovelaceYaml: yaml, display: site
            ? {installationId: site.id, installationName: site.name} : {reviewRequired: true}};
        const parsed = backendManager.parseLovelaceYaml(yaml);
        if (parsed.error) return parsed.error;
        const dashboard = parsed.document.views instanceof Array;
        if (origin && mode === "dashboard" && !dashboard) return qsTr("A dashboard needs a views list.");
        if (mode !== "import") {
            const current = lovelaceSettings(id);
            if (!current || original !== (current.lovelaceYaml || "") || dashboard !== (!id && isDashboard))
                return qsTr("The layout changed. Reopen the editor before saving.");
            if (mode === "edit" || mode === "append") {
                if ((current.display?.installationId || "") !== installationId)
                    return qsTr("Choose an entity from this dashboard’s home.");
                // Editing one card cannot approve the entire dashboard or
                // change the home selected for the other cards.
                settings.display = current.display || {reviewRequired: true};
                dashboardPath = typeof current.dashboardPath === "string" ? current.dashboardPath : "";
            } else if (!site && !current.display?.installationId) {
                settings.display = Object.assign({}, current.display, {reviewRequired: true});
            }
        }
        if (!dashboard) {
            const key = id || addWidget("HaLovelace", undefined, undefined, undefined, false);
            if (!key || !patchWidgetSettings(key, settings)) return qsTr("Could not add this card to the grid.");
            if (!id) selectWidget(key);
            return "";
        }
        settings.dashboard = true;
        if (dashboardPath.trim()) {
            settings.dashboardPath = LovelaceEditorLogic.dashboardPath(dashboardPath);
            if (!settings.dashboardPath) return qsTr("Enter the dashboard path only, for example /dashboard-home.");
        }
        const source = LovelaceEditorLogic.dashboardSource(origin, mode !== "import" ? dashboardSettings : null, installationId);
        if (source) settings.dashboardSource = source;
        if (mode !== "import") {
            // A local card save has already validated this exact source. Swap it
            // in place so the page, Back history and board camera stay attached.
            if ((mode === "edit" || mode === "append") && yaml !== original) {
                activeDashboard?.prepareCardEdit(editPath, parsed.document);
                dashboardReader.prepared = {source: yaml, result: parsed};
            }
            const replacement = Object.assign({}, dashboardWidget, {settings: settings});
            if (origin) {
                const failure = replaceDashboard(profile, replacement);
                if (failure) return failure;
            }
            dashboardWidget = replacement;
            // Replacing the whole dashboard opens its first view. Reset here,
            // before a slow load can overwrite a new pan or wheel gesture.
            if (mode === "dashboard" && yaml !== original) applyDefaultView();
            if (!origin) scheduleAutoSave("lovelace");
            return "";
        }
        const name = backendManager.sanitizeProfileName(newName);
        if (!newName.trim() || backendManager.listProfiles().some(item => item.toLowerCase() === name.toLowerCase()))
            return qsTr("Choose a new profile name. Existing profiles are never replaced.");
        const widget = {idKey: _newIdKey(), kind: "HaLovelace", title: "Lovelace",
                        posX: 0, posY: 0, w: 400, h: 280, settings: settings};
        if (!flushAutoSave() || !backendManager.saveProfile(name, {
                profile: {name: name, version: 1}, settings: captureProfileSettings(), widgets: [widget]}))
            return backendManager.lastError || qsTr("Could not save the dashboard.");
        if (!backendManager.saveSetting("profile.current", name))
            return qsTr("Profile saved. Open it from Profiles.");
        return "";
    }
    anchors.fill: parent
    focus: true
    clip: true

    // Layout locking is session-only: profiles always open ready to use.
    readonly property var homes: backendManager.homeAssistant?.installations ?? []
    property bool editMode: false
    property bool editModifier: false
    readonly property bool profileReady: _activeProfileName.length > 0
    // Ctrl+wheel must not reveal hidden HA cards and move the zoom target.
    readonly property bool editing: profileReady && (editMode || (editModifier && !isDashboard))
    onEditingChanged: if (!editing) stopInteraction()
    property real editReveal: editing ? 1 : 0
    Behavior on editReveal { enabled: Theme.menuAnimations; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    Rectangle {
        anchors.fill: parent
        z: 100
        color: "transparent"
        border.width: 2
        border.color: board.accentColor
        opacity: board.editReveal * 0.65
    }

    property bool deferInitialLoad: false
    property Item interactionCard: null
    readonly property real edgePanMargin: 64
    readonly property point edgePanVelocity: interactionCard && interactionCard.interacting
        ? Qt.point(edgeSpeed(interactionCard.interactionPointer.x, width),
                   edgeSpeed(interactionCard.interactionPointer.y, height)) : Qt.point(0, 0)
    readonly property bool edgePanning: edgePanDriver.running

    function edgeSpeed(position, extent) {
        const nearStart = Math.max(0, Math.min(1, (edgePanMargin - position) / edgePanMargin));
        const nearEnd = Math.max(0, Math.min(1, (position - extent + edgePanMargin) / edgePanMargin));
        return 640 * (nearEnd * nearEnd - nearStart * nearStart);
    }

    function stopInteraction() {
        if (interactionCard)
            interactionCard.interactionCancelled = true;
        interactionCard = null;
    }

    function revealGrowingCard(card) {
        if (!visible || exiting || _applyingProfile || interactionCard)
            return;
        const top = card.mapToItem(board, 0, 0).y;
        // Follow the expanding bottom while retaining access to the header.
        const dy = Math.min(Math.max(0, top - 24), Math.max(0, top + card.height * zoom + 24 - height));
        if (dy > 0) {
            cancelZoom();
            offsetY += dy;
        }
    }

    FrameAnimation {
        id: edgePanDriver
        running: board.visible && board.enabled && !board.exiting && !board._applyingProfile
            && !!board.interactionCard && board.interactionCard.interacting
            && (board.edgePanVelocity.x !== 0 || board.edgePanVelocity.y !== 0)
        onTriggered: {
            const card = board.interactionCard;
            const dt = Math.min(frameTime, 0.05);
            let dx = board.edgePanVelocity.x * dt;
            let dy = board.edgePanVelocity.y * dt;
            // Stop at widget size limits instead of scrolling forever there.
            if (card.resizing) {
                dx = Math.max((240 - card.width) * board.zoom, Math.min((1200 - card.width) * board.zoom, dx));
                dy = Math.max((card.minExpandedHeight - card.height) * board.zoom, Math.min((1600 - card.height) * board.zoom, dy));
            }
            board.offsetX += dx;
            board.offsetY += dy;
            if (wheelPan.running) {
                wheelPan.toX += dx;
                wheelPan.toY += dy;
            }
            card.updateInteraction();
        }
    }

    property bool inspectorOpen: false
    property rect inspectorGlowRect: Qt.rect(0, 0, 0, 0)
    property bool inspectorGlowActive: false
    readonly property alias promptGridGlow: promptGlow
    readonly property alias dropdownGridGlow: dropdownGlow
    readonly property bool widgetPickerOpen: ctx.visible
    property string inspectorPage: "widget"
    property string selectedWidgetId: ""
    // Keep unapplied edits across inspector and profile changes for this session.
    readonly property var widgetYamlDrafts: new Map()
    property int layoutRevision: 0
    property var tidyUndo: []
    property var alignment: ({
            x: null,
            y: null
        })
    property var widgetContextMenu: null
    property point widgetMenuWorldPosition: Qt.point(0, 0)
    property rect widgetMenuGlowRect: Qt.rect(0, 0, 0, 0)
    property bool menuGlowIsContext: false
    readonly property bool widgetMenuVisible: !exiting && !!widgetContextMenu && widgetContextMenu.visible
    function closeWidgetContextMenu() {
        if (widgetContextMenu)
            widgetContextMenu.close();
    }
    function activateWidgetContext(menu, worldPosition) {
        if (exiting)
            return;
        if (widgetContextMenu !== menu)
            closeWidgetContextMenu();
        ctx.close();
        widgetContextMenu = menu;
        widgetMenuWorldPosition = worldPosition;
        menuGlowIsContext = true;
    }
    onExitingChanged: if (exiting) {
        stopInteraction();
        closeWidgetContextMenu();
        cancelLinkPick();
        clearAlignmentGuides();
        cancelZoom();
        ctx.close();
    }
    readonly property var activeAlignment: widgetDragging ? alignment : widgetMenuVisible ? ({
            x: widgetMenuWorldPosition.x,
            y: widgetMenuWorldPosition.y
        }) : ctx.visible && ctx.placeAtPointer ? ({
            x: ctx.worldPosition.x,
            y: ctx.worldPosition.y
        }) : alignment
    property bool widgetDragging: false
    property rect dragRect: Qt.rect(0, 0, 0, 0)
    readonly property real dragGlowRadius: gridSize * 1.5
    property real dragGlowSpread: 0
    NumberAnimation {
        id: dragSpreadAnimation
        target: board
        property: "dragGlowSpread"
        easing.type: Easing.InOutCubic
    }
    function spreadDragGlow(value, duration) {
        dragSpreadAnimation.stop();
        dragSpreadAnimation.to = value;
        dragSpreadAnimation.duration = duration;
        dragSpreadAnimation.start();
    }
    property string placedWidgetId: ""
    property bool placementHolding: false
    property color dragLightColor: placedWidgetId.length && !widgetDragging ? Theme.placement : accentColor
    Behavior on dragLightColor {
        enabled: board.dragGlow > 0 && !board.widgetDragging && !board.exiting && !board._applyingProfile
        ColorAnimation {
            id: dragColorAnimation
            duration: 140
        }
    }
    Timer {
        id: placementTimer
        interval: 500
        onTriggered: {
            board.placementHolding = false;
            board.spreadDragGlow(0, 360);
            board.fadeDragGlow(0, 360);
        }
    }
    property real dragGlow: 0
    NumberAnimation {
        id: dragGlowAnimation
        target: board
        property: "dragGlow"
        easing.type: Easing.OutCubic
        onFinished: if (to === 0)
            board.placedWidgetId = ""
    }
    function fadeDragGlow(value, duration) {
        dragGlowAnimation.stop();
        dragGlowAnimation.to = value;
        dragGlowAnimation.duration = duration;
        dragGlowAnimation.easing.type = value === 0 ? Easing.InCubic : Easing.OutCubic;
        dragGlowAnimation.start();
    }
    readonly property int widgetCount: cardsModel.count
    readonly property var selectedWidget: {
        const revision = layoutRevision;
        const idx = indexForWidgetId(selectedWidgetId);
        if (idx < 0)
            return null;
        const m = cardsModel.get(idx);
        return {
            idKey: m.idKey,
            kind: m.kind,
            title: m.cardTitle,
            x: m.posX,
            y: m.posY,
            width: m.w,
            height: m.h,
            settings: m.settings
        };
    }
    signal profileApplied(string name)

    readonly property var widgetCatalogue: backendManager ? backendManager.widgetCatalogue : []
    readonly property var catalogueByKind: {
        const entries = Object.create(null);
        for (const entry of widgetCatalogue) entries[entry.kind] = entry;
        return entries;
    }
    function definition(kind) {
        return Object.prototype.hasOwnProperty.call(catalogueByKind, kind) ? catalogueByKind[kind] : {};
    }

    function desktopIconForEntity(row) {
        const library = backendManager ? backendManager.iconLibrary : null;
        return library && library.ready && row.icon ? library.canonicalId(row.icon) : "";
    }
    function defaultWidgetIcon(kind, settings) {
        if (kind === "HaEntity" && settings && settings.display && settings.display.icon)
            return settings.display.icon;
        return definition(kind).icon || "mdi:help-circle-outline";
    }

    function minimumCardHeight(kind) {
        return definition(kind).minimumHeight || 180;
    }

    function isNavigationKind(kind) {
        return definition(kind).navigation === true;
    }

    FontMetrics {
        id: jumpTextMetrics
        font.pixelSize: Theme.fontBody
        font.weight: Font.DemiBold
    }
    function jumpLabelFor(id) {
        const index = indexForWidgetId(id);
        if (index < 0)
            return qsTr("Choose destination");
        const item = cardsModel.get(index);
        if (linkPicking && linkPickSourceIdKey === id)
            return qsTr("Choose a destination…");
        if (item.cardTitle.length && !/^Jump (Link|link|shortcut)(?: #?\d+)?$/.test(item.cardTitle))
            return item.cardTitle;
        const target = item.settings && item.settings.targetIdKey ? String(item.settings.targetIdKey) : "";
        return titleForWidgetId(target) || (target.length ? qsTr("Destination removed") : qsTr("Choose destination"));
    }
    function homeLabelFor(id) {
        const index = indexForWidgetId(id);
        if (index < 0)
            return qsTr("Home");
        const item = cardsModel.get(index);
        if (item.cardTitle.length && !/^Home(?: [Mm]arker| shortcut)?(?: #?\d+)?$/.test(item.cardTitle))
            return item.cardTitle;
        return item.settings && item.settings.label !== undefined ? String(item.settings.label) : qsTr("Home");
    }
    function measuredJumpWidth(label) {
        return 82 + Math.ceil(Math.max(jumpTextMetrics.advanceWidth(label), jumpTextMetrics.boundingRect(label).width));
    }
    function layoutWidth(index, item) {
        if (!isNavigationKind(item.kind)) return item.w;
        const loaded = cardRepeater.itemAt(index)?.item;
        if (loaded) return loaded.shortcutWidth;
        if (item.settings?.iconOnly) return 44;
        if (Templates.expression(item.cardTitle) || Templates.expression(item.settings?.label)) return item.w;
        return measuredJumpWidth(item.kind === "HomeMarker" ? homeLabelFor(item.idKey) : jumpLabelFor(item.idKey));
    }
    function layoutHeight(index, item) {
        const card = cardRepeater.itemAt(index)?.item;
        return card?.stateReady ? card.height : item.startCollapsed ? 38 : item.startHeight;
    }
    // Keep a few recently visited cards for short pans. The board owns one eviction timer.
    readonly property var parkedCards: new Map()
    function parkCard(slot, canPark) {
        if (canPark) {
            parkedCards.set(slot, Date.now() + 1000);
            Qt.callLater(trimParkedCards);
        } else {
            parkedCards.delete(slot);
        }
    }
    function trimParkedCards() {
        const now = Date.now();
        for (const [slot, until] of Array.from(parkedCards)) {
            if (parkedCards.size <= 8 && until > now) {
                parkingTimer.interval = Math.max(1, until - now);
                parkingTimer.restart();
                return;
            }
            parkedCards.delete(slot);
            if (slot?.item?.canPark) {
                slot.sessionState = slot.item.sessionState;
                slot.item.cancelPendingBody();
                slot.active = false;
            }
        }
        parkingTimer.stop();
    }
    Timer { id: parkingTimer; onTriggered: board.trimParkedCards() }

    function nearViewport(x, y, w, h, margin = 80) {
        return (x + w) * zoom > offsetX - margin && x * zoom < offsetX + width + margin
            && (y + h) * zoom > offsetY - margin && y * zoom < offsetY + height + margin;
    }
    function refreshJumpWidths() {
        let changed = false;
        for (let i = 0; i < cardsModel.count; ++i) {
            const item = cardsModel.get(i);
            if (!isNavigationKind(item.kind))
                continue;
            const width = layoutWidth(i, item);
            if (item.w !== width) {
                cardsModel.setProperty(i, "w", width);
                changed = true;
            }
        }
        if (changed)
            layoutRevision++;
        return changed;
    }

    function configurationPage(kind) {
        return definition(kind).page || "";
    }

    function openInspector(page, id) {
        if (!profileReady && page !== "profiles") return;
        if (page === "widget") editMode = true;
        closeWidgetContextMenu();
        ctx.close();
        if (id !== undefined)
            selectWidget(id);
        inspectorPage = page || "widget";
        inspectorOpen = true;
    }

    function selectWidget(id) {
        const key = _sid(id);
        selectedWidgetId = indexForWidgetId(key) >= 0 ? key : "";
        if (selectedWidgetId.length && inspectorOpen)
            inspectorPage = "widget";
    }

    function followsEntityName(kind, title, settings) {
        if (typeof settings?.followEntityName === "boolean") return settings.followEntityName;
        const source = settings?.display?.entityId ? settings.display : settings?.action;
        const base = _defaultTitleForKind(kind);
        return title === base || (title.startsWith(base + " ") && /^#?\d+$/.test(title.slice(base.length + 1)))
            || (!!source?.entityName && title === source.entityName.slice(0, 100));
    }

    function updateWidgetTitle(id, title, followEntity, fromFile = false) {
        if (exiting)
            return;
        const idx = indexForWidgetId(id);
        const value = String(title).trim().slice(0, !fromFile && Templates.expression(title) ? 1024 : 100);
        if (idx < 0 || !value.length)
            return;
        const widget = cardsModel.get(idx);
        if (definition(widget.kind).filter && widget.settings?.followEntityName !== (followEntity === true))
            patchWidgetSettings(id, {followEntityName: followEntity === true});
        if (widget.cardTitle === value) return;
        cardsModel.setProperty(idx, "cardTitle", value);
        if (!fromFile && widget.kind === "Document" && widget.settings?.documentRef)
            patchWidgetSettings(id, {documentTitleTemplate: Templates.expression(value)});
        refreshJumpWidths();
        layoutRevision++;
        scheduleAutoSave("renameWidget");
    }

    function selectedWidgetYaml() {
        const widget = selectedWidget;
        if (!widget) return "";
        return backendManager.widgetYaml({
            idKey: widget.idKey, kind: widget.kind, title: widget.title,
            posX: widget.x, posY: widget.y, w: widget.width, h: widget.height, settings: widget.settings,
            state: cardState(indexForWidgetId(widget.idKey))
        });
    }

    function cardState(index) {
        const card = cardRepeater.itemAt(index)?.item;
        const m = cardsModel.get(index);
        return card?.stateReady ? {collapsed: card.collapsed, expandedHeight: card.expandedHeight}
                                : {collapsed: m.startCollapsed, expandedHeight: m.startHeight};
    }

    function applyWidgetYaml(profile, id, original, text) {
        const index = indexForWidgetId(id);
        if (exiting || _applyingProfile || index < 0 || selectedWidgetId !== id ||
            profile !== _activeProfileName || profile !== currentProfileName() || cardsModel.get(index).removing)
            return qsTr("Select the original widget and profile to apply these edits.");
        if (selectedWidgetYaml() !== original)
            return qsTr("The widget changed while you were editing. Reload its YAML before applying changes.");
        const result = backendManager.parseWidgetYaml(text);
        if (result.error) return result.error;
        const w = result.widget;
        if (w.idKey !== id) return qsTr("Keep the widget ID so links to it continue to work.");
        if (!w.title.trim() || w.title.length > (Templates.expression(w.title) ? 1024 : 100))
            return qsTr("Use up to 100 characters for a name or 1024 for a template.");
        const current = selectedWidget;
        if (w.kind !== current.kind && (!definition(w.kind).view || configurationPage(w.kind)))
            return qsTr("Choose a subtype from the widget catalogue.");
        if (w.kind === "HomeMarker" && current.kind !== "HomeMarker" && homeMarkerIdKey())
            return qsTr("This grid already has a Home marker.");
        if (isNavigationKind(w.kind)) {
            if (w.h !== 44) return qsTr("Navigation shortcuts are 44 pixels high.");
            if (current.kind === w.kind && w.w !== current.width)
                return qsTr("Shortcut width follows its label and icon.");
        } else if (((w.w !== current.width || isNavigationKind(current.kind)) && (w.w < 240 || w.w > 1200)) ||
                   ((w.h !== current.height || w.kind !== current.kind) && (w.h < minimumCardHeight(w.kind) || w.h > 1600))) {
            return qsTr("Use a width of 240–1200 and a height of %1–1600 board pixels.").arg(minimumCardHeight(w.kind));
        }
        for (const role of ["action", "display"]) {
            if (current.settings?.[role]?.reviewRequired && w.settings[role] && Object.keys(w.settings[role]).length)
                w.settings[role].reviewRequired = true;
        }
        const previousState = cardState(index);
        const nextState = w.state || previousState;
        const shortcut = isNavigationKind(w.kind);
        if (shortcut && (w.state?.collapsed || (current.kind === w.kind && w.state && w.state.expandedHeight !== 44)))
            return qsTr("Navigation shortcuts stay expanded at 44 pixels high.");
        let openHeight = nextState.expandedHeight;
        if (shortcut) openHeight = 44;
        else if (w.h !== current.height && openHeight === previousState.expandedHeight) openHeight = w.h;
        const minOpenHeight = Math.min(178, minimumCardHeight(w.kind));
        if (!shortcut && (openHeight < minOpenHeight || openHeight > 1600))
            return qsTr("Use an expanded height between %1 and 1600 board pixels.").arg(minOpenHeight);
        if (w.kind === current.kind && definition(w.kind).filter && w.title !== current.title
                && w.settings.followEntityName === current.settings?.followEntityName)
            w.settings.followEntityName = false;
        if (current.settings?.documentRef !== undefined || w.settings.documentRef !== undefined) {
            if (w.kind !== "Document" || !w.settings.documentRef) {
                if (w.title === current.title) w.title = _defaultTitleForKind(w.kind);
                clearDocumentSettings(w.settings);
            } else if (w.title !== current.title) {
                w.settings.documentTitleTemplate = Templates.expression(w.title);
            }
        }
        cardsModel.set(index, {kind: w.kind, cardTitle: w.title, posX: w.posX, posY: w.posY, w: w.w, h: w.h});
        cardsModel.setProperty(index, "settings", w.settings);
        cardsModel.setProperty(index, "startCollapsed", !shortcut && nextState.collapsed);
        cardsModel.setProperty(index, "startHeight", openHeight);
        const card = cardRepeater.itemAt(index)?.item;
        if (card) {
            card.collapsed = !shortcut && nextState.collapsed;
            card.applyExpandedHeight(openHeight);
        }
        tidyUndo = [];
        refreshJumpWidths();
        layoutRevision++;
        scheduleAutoSave("widgetYaml");
        return "";
    }

    function moveSelected(x, y) {
        if (exiting || !selectedWidgetId.length || !isFinite(x) || !isFinite(y))
            return;
        _persistCardMoved(selectedWidgetId, clamp(x, -10000000, 10000000), clamp(y, -10000000, 10000000));
    }

    function sizeSelected(width, height) {
        if (exiting || !selectedWidget || !isFinite(width) || !isFinite(height))
            return;
        _persistCardResized(selectedWidgetId, width, height);
    }

    function viewportForLayout(viewWidth = width) {
        return {
            x: (offsetX + 32) / zoom,
            y: (offsetY + 32) / zoom,
            width: Math.max(320, (viewWidth - 64) / zoom),
            height: (height - 64) / zoom
        };
    }

    function tidyLayout() {
        if (exiting || !cardsModel.count)
            return;
        tidyUndo = getWidgetsSnapshot();
        const positions = BoardLayout.tidy(getWidgetsSnapshot(true), viewportForLayout(), snapToGrid ? gridSize : 0);
        applyPositions(positions);
        scheduleAutoSave("tidyLayout");
        fitToWidgets();
    }

    function applyPositions(positions) {
        for (let i = 0; i < positions.length; ++i) {
            const p = positions[i];
            const idx = indexForWidgetId(p.idKey);
            if (idx < 0)
                continue;
            cardsModel.setProperty(idx, "posX", worldCoordinate(p.posX));
            cardsModel.setProperty(idx, "posY", worldCoordinate(p.posY));
        }
        layoutRevision++;
    }

    function undoTidyLayout() {
        if (exiting || !tidyUndo.length)
            return;
        applyPositions(tidyUndo);
        refreshJumpWidths();
        tidyUndo = [];
        scheduleAutoSave("undoTidy");
        fitToWidgets();
    }

    function fitToWidgets() {
        if (activeDashboard) {
            activeDashboard.resetPage();
            // Older profiles can contain native viewers outside the default page.
            if (cardsModel.count) revealWidgetBounds(BoardLayout.bounds(getWidgetsSnapshot(true)));
            return;
        }
        const area = BoardLayout.bounds(getWidgetsSnapshot(true));
        if (!area) {
            recenterView();
            return;
        }
        cancelZoom();
        zoom = clamp(Math.min(1, (width - 64) / area.width, (height - 64) / area.height), minZoom, maxZoom);
        targetZoom = zoom;
        centerOnWorldPoint(area.x + area.width / 2, area.y + area.height / 2);
    }

    function placementWidth(openingInspector = false) {
        // Reserve the full drawer even before its slide animation starts.
        return width - (openingInspector || inspectorOpen ? inspectorGlowRect.width : 0);
    }

    function placeAtPoint(point, w, h, count, viewWidth) {
        const viewport = {x: (offsetX + 16) / zoom, y: (offsetY + 16) / zoom,
            width: Math.max(1, viewWidth - 32) / zoom, height: Math.max(1, height - 32) / zoom};
        const block = BoardLayout.placeBlock(getWidgetsSnapshot(true), viewport, point,
                                             w, h, count, snapToGrid ? gridSize : 0);
        if (!block)
            widgetLimitReached(qsTr("No space within the grid limits. Move a widget or reduce the grid size and try again."));
        return block;
    }

    function revealWidgetBounds(area, viewWidth = width) {
        if (!area || viewWidth <= 32 || height <= 32) return;
        cancelZoom();
        const next = Math.max(minZoom, Math.min(zoom, (viewWidth - 32) / area.width, (height - 32) / area.height));
        function shift(offset, start, length, size) {
            // If a very large batch exceeds minimum zoom, keep its first viewer accessible.
            const first = start * next - 16;
            const last = (start + length) * next - size + 16;
            return Math.min(first, Math.max(last, offset * next / zoom));
        }
        offsetX = shift(offsetX, area.x, area.width, viewWidth);
        offsetY = shift(offsetY, area.y, area.height, height);
        zoom = next;
        targetZoom = next;
    }

    function setViewZoom(value) {
        const wx = currentCenterX, wy = currentCenterY;
        cancelZoom();
        zoom = clamp(value, minZoom, maxZoom);
        targetZoom = zoom;
        centerOnWorldPoint(wx, wy);
    }

    function showAlignmentGuides(id, x, y, width, height) {
        if (exiting)
            return;
        if (!widgetDragging) {
            cancelZoom();
            if (placedWidgetId !== id) {
                dragSpreadAnimation.stop();
                dragGlowAnimation.stop();
                dragGlow = 0;
                dragGlowSpread = 0;
            }
            spreadDragGlow(1, Math.max(80, 420 * (1 - dragGlowSpread)));
            fadeDragGlow(1, Math.max(80, 220 * (1 - dragGlow)));
        }
        widgetDragging = true;
        placementTimer.stop();
        placementHolding = false;
        placedWidgetId = "";
        // Keep both guides on the same leading edges throughout the drag.
        alignment = {
            x: x,
            y: y
        };
        dragRect = Qt.rect(x, y, width, height);
    }

    function finishWidgetDrag(id, x, y, width, height) {
        if (!widgetDragging || exiting || indexForWidgetId(id) < 0)
            return;
        dragRect = Qt.rect(x, y, width, height);
        placedWidgetId = id;
        widgetDragging = false;
        placementHolding = true;
        placementTimer.restart();
        alignment = {
            x: null,
            y: null
        };
    }

    function clearAlignmentGuides() {
        placementTimer.stop();
        dragSpreadAnimation.stop();
        dragGlowSpread = 0;
        dragGlowAnimation.stop();
        dragGlow = 0;
        placementHolding = false;
        placedWidgetId = "";
        widgetDragging = false;
        alignment = {
            x: null,
            y: null
        };
        dragColorAnimation.complete();
    }

    // ---- numeric safety (prevents NaN -> scenegraph asserts) ----
    function safeNumber(v, fallback) {
        const n = Number(v);
        return (isFinite(n) ? n : fallback);
    }
    function safeInt(v, fallback) {
        const n = Math.floor(Number(v));
        return (isFinite(n) ? n : fallback);
    }
    function clamp01(v, fallback) {
        const n = safeNumber(v, fallback);
        return Math.max(0.0, Math.min(1.0, n));
    }

    // Pan/zoom camera (offsets are in SCREEN pixels)
    property real offsetX: 0
    property real offsetY: 0
    property real zoom: 1.0
    readonly property real minZoom: 0.3
    readonly property real maxZoom: 4.0

    readonly property bool navigationRunning: navigationAnimation.running
    readonly property bool viewAnimating: navigationRunning || wheelPanning || zoomDriver.running || edgePanning
    readonly property string movingHome: viewAnimating && visible && enabled && isDashboard
        ? dashboardSettings.display?.installationId || "" : ""
    onMovingHomeChanged: backendManager?.homeAssistant?.setDashboardMotion(board, movingHome)
    // HUD state belongs to this window, outside the saved/zoomable profile.
    property bool performancePinned: false
    property bool profileTransitionRunning: false
    signal pageChangeStarted()
    property point navigationFrom: Qt.point(0, 0)
    property point navigationTo: Qt.point(0, 0)
    property real navigationProgress: 0
    property int navigationDurationMs: 550
    onNavigationProgressChanged: if (navigationRunning)
        updateNavigationPosition()
    onWidthChanged: if (navigationRunning)
        updateNavigationPosition()
    onHeightChanged: if (navigationRunning)
        updateNavigationPosition()
    onVisibleChanged: if (!visible) {
        cancelZoom();
        stopInteraction();
    }
    NumberAnimation {
        id: navigationAnimation
        target: board
        property: "navigationProgress"
        from: 0
        to: 1
        duration: board.navigationDurationMs
        easing.type: Easing.InOutCubic
        onFinished: board.updateNavigationPosition()
    }

    function navigationDurationFor(settings) {
        const value = settings && settings.panDurationMs !== undefined ? settings.panDurationMs : 550;
        return clamp(safeInt(value, 550), 100, 3000);
    }

    function updateNavigationPosition() {
        const wx = navigationFrom.x + (navigationTo.x - navigationFrom.x) * navigationProgress;
        const wy = navigationFrom.y + (navigationTo.y - navigationFrom.y) * navigationProgress;
        offsetX = wx * zoom - width * 0.5;
        offsetY = wy * zoom - height * 0.5;
    }

    function cancelNavigation() {
        navigationAnimation.stop();
        wheelPan.running = false;
    }

    // Wheel and touchpad deltas are screen pixels. Keep one exact destination
    // across both axes, even when several events arrive between rendered frames.
    readonly property bool wheelPanning: wheelPan.running
    function queueWheelPan(dx, dy, precise) {
        if ((!dx && !dy) || !isFinite(dx) || !isFinite(dy)) return;
        if (!wheelPan.running) {
            cancelZoom();
            wheelPan.toX = offsetX;
            wheelPan.toY = offsetY;
        }
        wheelPan.toX += dx;
        wheelPan.toY += dy;
        wheelPan.remaining = precise ? 0.065 : 0.12;
        wheelPan.running = wheelPan.toX !== offsetX || wheelPan.toY !== offsetY;
    }

    FrameAnimation {
        id: wheelPan
        property real toX
        property real toY
        property real remaining
        onTriggered: {
            // Sample the remaining cubic ease-out at the display's frame rate.
            // A new delta can retarget it without restarting the frame clock.
            const dt = Math.min(frameTime, 0.04);
            if (dt >= remaining || Math.max(Math.abs(toX - board.offsetX), Math.abs(toY - board.offsetY)) < 0.05) {
                board.offsetX = toX;
                board.offsetY = toY;
                running = false;
            } else {
                const step = 1 - Math.pow(1 - dt / remaining, 3);
                remaining -= dt;
                board.offsetX += (toX - board.offsetX) * step;
                board.offsetY += (toY - board.offsetY) * step;
            }
            board.interactionCard?.updateInteraction();
        }
    }

    // Smooth zoom (wheel only)
    property bool smoothZoom: backendManager ? (backendManager.loadSetting("board.smoothZoom", false) ? true : false) : true
    property int smoothZoomMs: backendManager ? Math.max(1, safeInt(backendManager.loadSetting("board.smoothZoomMs", 90), 90)) : 90

    // Internal zoom driver state
    property real targetZoom: 1.0

    // Wheel-zoom anchor (keeps cursor point locked while zooming)
    property real _zoomAnchorWX: 0
    property real _zoomAnchorWY: 0
    property real _zoomAnchorSX: 0
    property real _zoomAnchorSY: 0

    // Board settings (profile-backed)
    property bool snapToGrid: backendManager ? (backendManager.loadSetting("board.snapToGrid", true) ? true : false) : true
    property int gridSize: backendManager ? Math.max(1, safeInt(backendManager.loadSetting("board.gridSize", 20), 20)) : 20
    property real defaultZoom: backendManager ? safeNumber(backendManager.loadSetting("board.defaultZoom", 1.0), 1.0) : 1.0

    // Wheel zoom sensitivity (multiplies wheel delta)
    property real zoomSensitivity: backendManager ? safeNumber(backendManager.loadSetting("board.zoomSensitivity", 1.0), 1.0) : 1.0

    // --- zoom performance toggles (from GridSettingsWidget) ---
    property bool zoomCoalesceWheel: backendManager ? (backendManager.loadSetting("board.zoomCoalesceWheel", true) ? true : false) : true
    property bool zoomHideHudWhileZooming: backendManager ? (backendManager.loadSetting("board.zoomHideHudWhileZooming", false) ? true : false) : false

    // ---- Grid appearance (shader uniforms) ----
    property string gridBgHex: backendManager ? backendManager.loadSetting("board.gridBgHex", "#10151e").toString() : "#10151e"
    property real gridBgAlpha: backendManager
        ? clamp01(backendManager.loadSetting("board.gridBgAlpha", Theme.defaultBoardBackground.a), Theme.defaultBoardBackground.a)
        : Theme.defaultBoardBackground.a

    property string gridMinorHex: backendManager ? backendManager.loadSetting("board.gridMinorHex", "#16212b").toString() : "#16212b"
    property real gridMinorAlpha: backendManager ? clamp01(backendManager.loadSetting("board.gridMinorAlpha", 1.0), 1.0) : 1.0

    property string gridMajorHex: backendManager ? backendManager.loadSetting("board.gridMajorHex", "#273343").toString() : "#273343"
    property real gridMajorAlpha: backendManager ? clamp01(backendManager.loadSetting("board.gridMajorAlpha", 1.0), 1.0) : 1.0

    function _sid(v) {
        return (v === undefined || v === null) ? "" : String(v);
    }

    function _rgbFromHex(hex) {
        let s = _sid(hex).trim();
        if (s.length === 0)
            s = "000000";
        if (s[0] === "#")
            s = s.slice(1);
        if (s.length === 3)
            s = s[0] + s[0] + s[1] + s[1] + s[2] + s[2];
        if (s.length < 6) {
            while (s.length < 6)
                s = s + "0";
        }
        const r = parseInt(s.slice(0, 2), 16);
        const g = parseInt(s.slice(2, 4), 16);
        const b = parseInt(s.slice(4, 6), 16);
        return {
            r: r / 255.0,
            g: g / 255.0,
            b: b / 255.0
        };
    }

    function _colorFromHexAlpha(hex, a) {
        const rgb = _rgbFromHex(hex);
        const aa = clamp01(a, 1.0);
        return Qt.rgba(rgb.r, rgb.g, rgb.b, aa);
    }

    property color gridBgColor: _colorFromHexAlpha(gridBgHex, gridBgAlpha)
    property color gridMinorColor: _colorFromHexAlpha(gridMinorHex, gridMinorAlpha)
    property color gridMajorColor: _colorFromHexAlpha(gridMajorHex, gridMajorAlpha)

    // Busy flag for "actively zooming"
    property bool _wheelBusy: false
    readonly property bool _zoomingNow: (_wheelBusy || zoomDriver.running)

    // Spawn timings
    readonly property int spawnDurationMs: 200
    readonly property int spawnStaggerMs: 12

    // Exit timings
    readonly property int exitDurationMs: 180
    readonly property int exitStaggerMs: 12

    // Exit sequence control
    property bool exiting: false
    property bool _exitRunning: false
    property bool _exitResetAfter: false
    property int _exitPending: 0
    property var _exitCallback: null
    signal exitSequenceFinished

    // --- Link picking state (JumpLink) ---
    property bool linkPicking: false
    property string linkPickSourceIdKey: ""
    property string linkPickField: ""
    property string linkPickProfile: ""

    // --- Profile apply guard / tracking ---
    property bool _applyingProfile: false
    property int _profileRevision: 0
    property bool _incubateDashboard: false
    property string _activeProfileName: ""

    // Autosave debounce
    property bool suppressAutoSave: false
    property string _autoSaveReason: ""
    property string _autoSaveProfileName: ""
    property var _pendingProfileData: null
    property string _pendingProfileName: ""
    readonly property color accentColor: Theme.accent
    readonly property real currentCenterX: (offsetX + width / 2) / Math.max(minZoom, zoom)
    readonly property real currentCenterY: (offsetY + height / 2) / Math.max(minZoom, zoom)
    readonly property var window: board.Window.window

    // Home-center retry (for init / profile swaps where size isn't ready yet)
    property int _homeCenterTries: 0
    Timer {
        id: homeCenterRetry
        interval: 16
        repeat: false
        onTriggered: {
            if (_homeCenterTries <= 0)
                return;
            _homeCenterTries -= 1;
            const ok = centerOnHomeMarkerIfAny();
            console.log("[WidgetBoard] homeCenterRetry triesLeft=", _homeCenterTries, "ok=", ok, "size=", board.width, "x", board.height);
            if (!ok && _homeCenterTries > 0)
                homeCenterRetry.restart();
        }
    }

    function clamp(v, lo, hi) {
        return Math.max(lo, Math.min(hi, v));
    }

    // ---- helpers: find/update model rows ----
    function indexForWidgetId(idKey) {
        const want = _sid(idKey);
        if (!want) return -1;
        for (let i = 0; i < cardsModel.count; i++) {
            const m = cardsModel.get(i);
            if (_sid(m.idKey) === want)
                return i;
        }
        return -1;
    }

    function dumpWidgetIds(tag) {
        const ids = [];
        for (let i = 0; i < cardsModel.count; i++) {
            const m = cardsModel.get(i);
            ids.push(_sid(m.idKey) + ":" + _sid(m.kind));
        }
        console.log("[WidgetBoard] dumpWidgetIds", tag, "count=", cardsModel.count, "ids=", JSON.stringify(ids));
    }

    function titleForWidgetId(idKey) {
        const idx = indexForWidgetId(idKey);
        if (idx < 0)
            return "";
        const m = cardsModel.get(idx);
        if (!Templates.literalTitle(m.kind, m.settings) && Templates.expression(m.cardTitle))
            return cardRepeater.itemAt(idx)?.item?.title || definition(m.kind).title || m.kind;
        return (m && m.cardTitle !== undefined) ? String(m.cardTitle) : "";
    }

    function patchWidgetSettings(idKey, patch) {
        const key = _sid(idKey);
        const idx = indexForWidgetId(key);
        if (idx < 0) {
            console.warn("[WidgetBoard] patchWidgetSettings: no widget idKey=", key);
            dumpWidgetIds("patch-miss");
            return false;
        }

        const m = cardsModel.get(idx);
        const cur = (m.settings !== undefined && m.settings !== null) ? m.settings : ({});
        const next = ({});
        for (const k in cur)
            next[k] = cur[k];
        for (const p in patch) {
            if (patch[p] === undefined) delete next[p];
            else next[p] = patch[p];
        }


        cardsModel.set(idx, {
            idKey: m.idKey,
            kind: m.kind,
            cardTitle: m.cardTitle,
            posX: m.posX,
            posY: m.posY,
            w: m.w,
            h: m.h,
            settings: next,
            spawnDelayRoleMs: 0,
            removing: (m.removing === true)
        });

        layoutRevision++;
        refreshJumpWidths();
        scheduleAutoSave("widgetSettings");
        return true;
    }

    function setPrimaryHomeMarker(idKey) {
        const want = _sid(idKey);
        const index = indexForWidgetId(want);
        if (exiting || index < 0 || cardsModel.get(index).kind !== "HomeMarker")
            return;

        suppressAutoSave = true;

        for (let i = 0; i < cardsModel.count; i++) {
            const m = cardsModel.get(i);
            if (_sid(m.kind) !== "HomeMarker" || m.removing === true)
                continue;
            const cur = (m.settings !== undefined && m.settings !== null) ? m.settings : ({});
            const next = ({});
            for (const k in cur)
                next[k] = cur[k];
            next.primary = (_sid(m.idKey) === want);

            cardsModel.set(i, {
                idKey: m.idKey,
                kind: m.kind,
                cardTitle: m.cardTitle,
                posX: m.posX,
                posY: m.posY,
                w: m.w,
                h: m.h,
                settings: next,
                spawnDelayRoleMs: 0,
                removing: (m.removing === true)
            });
        }

        suppressAutoSave = false;
        layoutRevision++;
        scheduleAutoSave("homePrimary");
    }

    // ---- deletion ----
    function requestRemoveWidget(idKey) {
        if (exiting || _exitRunning)
            return;
        const key = _sid(idKey);
        const idx = indexForWidgetId(key);
        if (idx < 0)
            return;
        const m = cardsModel.get(idx);
        if (m.removing === true)
            return;
        if (linkPicking && linkPickSourceIdKey === key)
            cancelLinkPick();
        console.log("[WidgetBoard] requestRemoveWidget idKey=", key, "kind=", m.kind, "title=", m.cardTitle);
        tidyUndo = [];
        if (selectedWidgetId === key)
            selectedWidgetId = "";
        if (placedWidgetId === key)
            clearAlignmentGuides();
        if (!cardRepeater.itemAt(idx)?.item) {
            _finalizeWidgetRemoval(key);
            return;
        }
        cardsModel.setProperty(idx, "removing", true);
        layoutRevision++;
        scheduleAutoSave("removeWidget");
    }

    function _finalizeWidgetRemoval(idKey) {
        const key = _sid(idKey);
        const idx = indexForWidgetId(key);
        if (idx < 0)
            return;
        console.log("[WidgetBoard] finalizeWidgetRemoval idKey=", key);
        cardsModel.remove(idx);
        refreshJumpWidths();
        layoutRevision++;
        scheduleAutoSave("removeWidget");
    }

    // ---- geometry persistence (move/resize) ----
    function _persistCardMoved(idKey, nx, ny) {
        const key = _sid(idKey);
        const idx = indexForWidgetId(key);
        if (idx < 0 || exiting || !isFinite(nx) || !isFinite(ny))
            return;
        const sx = worldCoordinate(applySnapX(Number(nx)));
        const sy = worldCoordinate(applySnapY(Number(ny)));

        cardsModel.setProperty(idx, "posX", sx);
        cardsModel.setProperty(idx, "posY", sy);
        tidyUndo = [];
        layoutRevision++;
        if (!widgetDragging)
            clearAlignmentGuides();
        scheduleAutoSave("moveWidget");
        return {
            x: sx,
            y: sy
        };
    }

    function _persistCardResized(idKey, nw, nh) {
        const key = _sid(idKey);
        const idx = indexForWidgetId(key);
        if (idx < 0 || exiting || !isFinite(nw) || !isFinite(nh))
            return;
        if (isNavigationKind(cardsModel.get(idx).kind))
            return;
        const w2 = clamp(Number(nw), 240, 1200);
        const h2 = clamp(Number(nh), minimumCardHeight(cardsModel.get(idx).kind), 1600);

        cardsModel.setProperty(idx, "w", w2);
        cardsModel.setProperty(idx, "h", h2);
        cardsModel.setProperty(idx, "startHeight", h2);
        tidyUndo = [];
        layoutRevision++;
        scheduleAutoSave("resizeWidget");
        return {
            w: w2,
            h: h2
        };
    }

    // ---- viewport centering ----
    function centerOnWorldPoint(wx, wy, navigationSettings) {
        if (exiting || !isFinite(wx) || !isFinite(wy))
            return;
        cancelZoom();
        if (navigationSettings && navigationSettings.panAnimated !== false && (Math.abs(wx - currentCenterX) > 0.01 || Math.abs(wy - currentCenterY) > 0.01)) {
            navigationFrom = Qt.point(currentCenterX, currentCenterY);
            navigationTo = Qt.point(wx, wy);
            navigationDurationMs = navigationDurationFor(navigationSettings);
            navigationProgress = 0;
            navigationAnimation.start();
        } else {
            const z = Math.max(0.0001, zoom);
            offsetX = wx * z - width * 0.5;
            offsetY = wy * z - height * 0.5;
        }
    }

    function centerOnWidgetId(idKey, navigationSettings) {
        const key = _sid(idKey);
        const idx = indexForWidgetId(key);
        console.log("[WidgetBoard] centerOnWidgetId idKey=", key, "idx=", idx, "zoom=", zoom, "size=", width, "x", height);
        if (idx < 0) {
            dumpWidgetIds("center-miss");
            return;
        }
        const m = cardsModel.get(idx);
        const wx = Number(m.posX) + layoutWidth(idx, m) * 0.5;
        const wy = Number(m.posY) + layoutHeight(idx, m) * 0.5;
        centerOnWorldPoint(wx, wy, navigationSettings);
    }

    function homeMarkerIdKey() {
        let first = "";
        let primary = "";

        for (let i = 0; i < cardsModel.count; i++) {
            const m = cardsModel.get(i);
            if (_sid(m.kind) !== "HomeMarker" || m.removing === true)
                continue;
            const id = _sid(m.idKey);
            if (!first.length)
                first = id;

            const s = (m.settings !== undefined && m.settings !== null) ? m.settings : ({});
            if (s.primary === true)
                primary = id;
        }

        return primary.length ? primary : first;
    }

    function goHome(idKey, animate) {
        const index = indexForWidgetId(idKey);
        if (exiting || index < 0 || width < 2 || height < 2)
            return false;
        const marker = cardsModel.get(index);
        if (marker.kind !== "HomeMarker" || marker.removing === true)
            return false;
        centerOnWidgetId(idKey, animate === false ? null : (marker.settings || {}));
        return true;
    }

    function centerOnHomeMarkerIfAny(animate) {
        return goHome(homeMarkerIdKey(), animate === true);
    }

    function returnHome() {
        if (!centerOnHomeMarkerIfAny(true) && !exiting)
            centerOnWorldPoint(0, 0, {});
    }

    function applyDefaultView(pageX = 0) {
        cancelZoom();
        zoom = clamp(defaultZoom, minZoom, maxZoom);
        targetZoom = zoom;
        offsetX = pageX * zoom;
        offsetY = 0;
    }

    function recenterView() {
        console.log("[WidgetBoard] recenterView defaultZoom=", defaultZoom);
        applyDefaultView();

        if (homeMarkerIdKey().length && !centerOnHomeMarkerIfAny()) {
            _homeCenterTries = 60;
            homeCenterRetry.restart();
        }
    }

    // ---- link picking API ----
    function beginLinkPick(sourceIdKey, fieldName) {
        const index = indexForWidgetId(sourceIdKey);
        if (exiting || index < 0 || cardsModel.get(index).kind !== "JumpLink" || cardsModel.get(index).removing)
            return;
        cancelZoom();
        linkPicking = true;
        linkPickProfile = _activeProfileName;
        linkPickSourceIdKey = _sid(sourceIdKey);
        linkPickField = _sid(fieldName || "");
        refreshJumpWidths();
        console.log("[WidgetBoard] beginLinkPick src=", linkPickSourceIdKey, "field=", linkPickField);
        dumpWidgetIds("beginLinkPick");
    }

    function cancelLinkPick() {
        console.log("[WidgetBoard] cancelLinkPick");
        linkPicking = false;
        linkPickSourceIdKey = "";
        linkPickField = "";
        linkPickProfile = "";
        refreshJumpWidths();
    }

    function pickLinkTarget(targetIdKey) {
        if (!linkPicking)
            return;
        if (exiting || linkPickProfile !== _activeProfileName) {
            cancelLinkPick();
            return;
        }
        const src = _sid(linkPickSourceIdKey);
        const tgt = _sid(targetIdKey);

        console.log("[WidgetBoard] pickLinkTarget src=", src, "tgt=", tgt, "field=", linkPickField);

        if (indexForWidgetId(src) < 0 || indexForWidgetId(tgt) < 0 || !linkPickField.length) {
            cancelLinkPick();
            return;
        }
        if (!tgt.length) {
            cancelLinkPick();
            return;
        }
        if (tgt === src) {
            cancelLinkPick();
            return;
        }

        const patch = ({});
        patch[linkPickField] = tgt;
        patchWidgetSettings(src, patch);
        cancelLinkPick();
    }

    Keys.onEscapePressed: event => {
        if (linkPicking)
            cancelLinkPick();
        else
            event.accepted = false;
    }

    // ---- profile switching trigger ----
    function _applyProfileByName(name) {
        if (!backendManager)
            return;
        const n = _sid(name);
        if (!n.length)
            return;
        console.log("[WidgetBoard] _applyProfileByName name=", n, "active=", _activeProfileName);
        if (_activeProfileName === n && !_exitRunning)
            return;
        profileTransitionRunning = true;
        const p = backendManager.loadProfile(n);
        applyProfileDataWithTransition(p, n);
    }

    function selectProfile(name) {
        return !!backendManager && flushAutoSave() && backendManager.selectProfile(name);
    }
    Connections {
        target: backendManager
        function onProfileAboutToChange(oldName, newName) {
            if (!board.flushAutoSave()) {
                backendManager.rejectProfileChange();
                return;
            }
            board.pageChangeStarted();
        }
        function onProfileSnapshotRequested() { board.flushAutoSave(); }
        function onSettingsChanged(key, value) {
            if (key === "profile.current") {
                console.log("[WidgetBoard] settingsChanged profile.current ->", value, "applyingProfile=", _applyingProfile);
                if (_applyingProfile)
                    return;
                if (!_loadedAfterSplash)
                    return;
                board._applyProfileByName(value);
                return;
            }

            // board/grid numeric/toggles
            if (key === "board.snapToGrid")
                snapToGrid = (value ? true : false);
            else if (key === "board.gridSize")
                gridSize = Math.max(1, safeInt(value, gridSize));
            else if (key === "board.defaultZoom")
                defaultZoom = safeNumber(value, defaultZoom);
            else if (key === "board.smoothZoom")
                smoothZoom = (value ? true : false);
            else if (key === "board.smoothZoomMs")
                smoothZoomMs = Math.max(1, safeInt(value, smoothZoomMs));
            else if (key === "board.zoomSensitivity")
                zoomSensitivity = safeNumber(value, zoomSensitivity);
            else if (key === "board.zoomCoalesceWheel")
                zoomCoalesceWheel = (value ? true : false);
            else if (key === "board.zoomHideHudWhileZooming")
                zoomHideHudWhileZooming = (value ? true : false);
            else

            // grid appearance
            if (key === "board.gridBgHex")
                gridBgHex = String(value);
            else if (key === "board.gridBgAlpha")
                gridBgAlpha = clamp01(value, (isFinite(gridBgAlpha) ? gridBgAlpha : Theme.defaultBoardBackground.a));
            else if (key === "board.gridMinorHex")
                gridMinorHex = String(value);
            else if (key === "board.gridMinorAlpha")
                gridMinorAlpha = clamp01(value, (isFinite(gridMinorAlpha) ? gridMinorAlpha : 1.0));
            else if (key === "board.gridMajorHex")
                gridMajorHex = String(value);
            else if (key === "board.gridMajorAlpha")
                gridMajorAlpha = clamp01(value, (isFinite(gridMajorAlpha) ? gridMajorAlpha : 1.0));
        }
    }

    Timer {
        id: wheelBusyGate
        interval: 140
        repeat: false
        onTriggered: board._wheelBusy = false
    }

    function _markWheelBusy() {
        board._wheelBusy = true;
        wheelBusyGate.restart();
    }

    function cancelZoom() {
        homeCenterRetry.stop();
        _homeCenterTries = 0;
        cancelNavigation();
        _wheelAccumDy = 0;
        targetZoom = zoom;
        zoomDriver.running = false;
    }

    function worldCoordinate(v) {
        return BoardLayout.worldCoordinate(v);
    }

    function gridSnap(v) {
        const g = Math.max(1, gridSize);
        return Math.round(v / g) * g;
    }

    function applySnapX(wx) {
        return snapToGrid ? gridSnap(wx) : wx;
    }

    function applySnapY(wy) {
        return snapToGrid ? gridSnap(wy) : wy;
    }

    // ---- wheel coalescing ----
    property real _wheelAccumDy: 0
    property real _wheelAccumX: 0
    property real _wheelAccumY: 0

    function queueWheelZoom(dy, sx, sy) {
        cancelNavigation();
        _markWheelBusy();
        _wheelAccumDy += dy;
        _wheelAccumX = sx;
        _wheelAccumY = sy;
        zoomDriver.running = true;
    }

    function wheelZoomImmediateAt(factor, screenX, screenY) {
        cancelNavigation();
        _markWheelBusy();

        const oldZ = Math.max(0.0001, zoom);
        // Each tick advances the pending target. Use the displayed zoom only
        // for the anchor so a moving pointer stays over the same world point.
        const base = smoothZoom && zoomDriver.running ? targetZoom : oldZ;
        const nz = clamp(base * factor, minZoom, maxZoom);
        if (Math.abs(nz - base) < 0.0000005)
            return;
        const wx = (screenX + offsetX) / oldZ;
        const wy = (screenY + offsetY) / oldZ;

        if (smoothZoom) {
            _wheelAccumDy = 0;
            _wheelAccumX = screenX;
            _wheelAccumY = screenY;
            _zoomAnchorWX = wx;
            _zoomAnchorWY = wy;
            _zoomAnchorSX = screenX;
            _zoomAnchorSY = screenY;
            targetZoom = nz;
            zoomDriver.running = true;
        } else {
            cancelZoom();
            zoom = nz;
            targetZoom = nz;
            offsetX = wx * nz - screenX;
            offsetY = wy * nz - screenY;
            interactionCard?.updateInteraction();
        }
    }

    FrameAnimation {
        id: zoomDriver
        running: false

        onTriggered: {
            // Hard guard: if anything went NaN, reset instead of killing scenegraph
            if (!isFinite(board.zoom) || !isFinite(board.targetZoom) || !isFinite(board.offsetX) || !isFinite(board.offsetY)) {
                console.warn("[WidgetBoard] zoom state NaN -> reset");
                board.zoom = board.clamp(board.defaultZoom, board.minZoom, board.maxZoom);
                board.targetZoom = board.zoom;
                board.offsetX = 0;
                board.offsetY = 0;
                running = false;
                return;
            }

            // Use the animation driver's high-resolution, monotonic interval
            // even on the first frame of a new wheel gesture.
            const dt = frameTime * 1000;

            const dy = board._wheelAccumDy;
            if (dy !== 0) {
                board._wheelAccumDy = 0;

                const curZ = Math.max(0.0001, board.zoom);

                board._zoomAnchorWX = (board._wheelAccumX + board.offsetX) / curZ;
                board._zoomAnchorWY = (board._wheelAccumY + board.offsetY) / curZ;
                board._zoomAnchorSX = board._wheelAccumX;
                board._zoomAnchorSY = board._wheelAccumY;

                const base = Math.pow(1.1, 1.0 / 120.0);
                const factor = Math.pow(base, dy);
                board.targetZoom = board.clamp(board.targetZoom * factor, board.minZoom, board.maxZoom);
            }

            var z;
            if (board.smoothZoom) {
                const tau = Math.max(1, board.smoothZoomMs);
                const a = 1 - Math.pow(0.001, dt / tau);
                z = board.zoom + (board.targetZoom - board.zoom) * a;
            } else {
                z = board.targetZoom;
            }

            if (Math.abs(board.targetZoom - z) < 0.0002)
                z = board.targetZoom;

            if (Math.abs(z - board.zoom) > 0.0000005) {
                board.zoom = z;
                board.offsetX = board._zoomAnchorWX * z - board._zoomAnchorSX;
                board.offsetY = board._zoomAnchorWY * z - board._zoomAnchorSY;
                board.interactionCard?.updateInteraction();
            }

            if (z === board.targetZoom) running = false;
        }
    }

    function panBy(dx, dy) {
        cancelZoom();
        offsetX += dx;
        offsetY += dy;
        interactionCard?.updateInteraction();
    }

    // ---- autosave ----
    Timer {
        id: autoSaveTimer
        interval: 250
        repeat: false
        onTriggered: doAutoSave()
    }

    function scheduleAutoSave(reason) {
        if (suppressAutoSave || _applyingProfile || exiting || !backendManager)
            return;
        if (!_activeProfileName.length || _activeProfileName !== currentProfileName())
            return;
        _autoSaveProfileName = _activeProfileName;
        _autoSaveReason = reason || "change";
        autoSaveTimer.restart();
    }

    function flushAutoSave() {
        if (!_autoSaveProfileName.length)
            return true;
        autoSaveTimer.stop();
        return doAutoSave();
    }

    function currentProfileName() {
        if (!backendManager)
            return "default";
        const def = backendManager.loadSetting("profile.default", "default").toString();
        const cur = backendManager.loadSetting("profile.current", def).toString();
        return (cur && cur.length) ? cur : def;
    }

    function captureProfileSettings() {
        return backendManager ? backendManager.currentProfileSettings() : {};
    }

    function getWidgetsSnapshot(forLayout = false) {
        // Keep the imported YAML as the first record. Native widgets share
        // its camera, but only these widgets participate in automatic layout.
        const out = isDashboard && !forLayout ? [dashboardWidget] : [];
        for (let i = 0; i < cardsModel.count; i++) {
            const m = cardsModel.get(i);
            if (m.removing)
                continue;
            out.push({
                idKey: _sid(m.idKey) // ALWAYS string
                ,
                kind: m.kind,
                title: m.cardTitle,
                posX: m.posX,
                posY: m.posY,
                w: forLayout ? layoutWidth(i, m) : m.w,
                h: forLayout ? layoutHeight(i, m) : m.h,
                state: cardState(i),
                settings: (m.settings !== undefined ? m.settings : {})
            });
        }
        return out;
    }

    function doAutoSave() {
        const name = _autoSaveProfileName;
        if (!name.length)
            return true;
        if (_applyingProfile || name !== _activeProfileName || name !== currentProfileName()) {
            _autoSaveProfileName = "";
            return false;
        }
        const accepted = backendManager.queueProfileSave(name, {
            profile: {
                name: name,
                version: 1
            },
            settings: captureProfileSettings(),
            widgets: getWidgetsSnapshot()
        });
        if (accepted)
            _autoSaveProfileName = "";
        return accepted;
    }

    function _listLen(list) {
        if (!list)
            return 0;
        if (list.length !== undefined)
            return Number(list.length);
        if (list.count !== undefined)
            return Number(list.count);
        if (list.size !== undefined)
            return Number(list.size);
        return 0;
    }
    function _listItem(list, i) {
        if (!list)
            return undefined;
        if (list.get !== undefined)
            return list.get(i);
        return list[i];
    }

    function _defaultTitleForKind(kind) {
        const entry = definition(kind);
        return entry.cardTitle || entry.title || kind || "Widget";
    }

    function _nextIndexForKind(kind) {
        let c = 0;
        for (let i = 0; i < cardsModel.count; i++) {
            const m = cardsModel.get(i);
            if (m.kind === kind)
                c++;
        }
        return c + 1;
    }

    function _newIdKey() {
        return String(Date.now()) + "_" + String(Math.floor(Math.random() * 1000000));
    }

    function applyWidgetsSnapshot(list, animate, states) {
        if (!profileReady) return;
        if (!list)
            list = [];
        if (animate === undefined)
            animate = true;

        console.log("[WidgetBoard] applyWidgetsSnapshot len=", _listLen(list), "animate=", animate);

        suppressAutoSave = true;
        closeWidgetContextMenu();
        cancelLinkPick();
        selectedWidgetId = "";
        tidyUndo = [];
        clearAlignmentGuides();
        homeCenterRetry.stop();
        _homeCenterTries = 0;
        cardsModel.clear();

        // Old profiles may contain several Homes. Keep the primary (or first),
        // redirect links, and write the normalized layout on the next save.
        let retainedHome = "";
        const removedHomes = [];
        for (let i = 0; i < _listLen(list); ++i) {
            const candidate = _listItem(list, i);
            if (candidate.kind === "HomeMarker") {
                removedHomes.push(_sid(candidate.idKey));
                if (!retainedHome.length || (candidate.settings && candidate.settings.primary === true))
                    retainedHome = _sid(candidate.idKey);
            }
        }
        const counts = ({});
        let fixedAny = false;

        const rows = [];
        const n = _listLen(list);
        for (let i = 0; i < n; i++) {
            const it = _listItem(list, i) || {};
            const k = (it.kind || "Performance");
            if (k === "HomeMarker" && _sid(it.idKey) !== retainedHome) {
                fixedAny = true;
                continue;
            }
            if (k === "JumpLink" && it.settings && _sid(it.settings.targetIdKey) !== retainedHome
                    && removedHomes.includes(_sid(it.settings.targetIdKey))) {
                it.settings = Object.assign({}, it.settings, {targetIdKey: retainedHome});
                fixedAny = true;
            }
            // These tools now live in the inspector; their profile settings stay intact.
            if (configurationPage(k).length || k === "HomeAssistant") {
                fixedAny = true;
                continue;
            }
            if (isNavigationKind(k) && it.h !== 44)
                fixedAny = true;
            counts[k] = (counts[k] || 0) + 1;

            const base = _defaultTitleForKind(k);
            const rawTitle = (it.title !== undefined ? String(it.title) : "");
            const useTitle = !rawTitle.trim().length ? (base + " #" + counts[k]) : rawTitle;
            if (!rawTitle.trim().length)
                fixedAny = true;

            const idKeyStr = (it.idKey !== undefined) ? _sid(it.idKey) : _newIdKey();
            const state = it.state || states?.[idKeyStr];
            const cardHeight = isNavigationKind(k) ? 44 : Math.max(minimumCardHeight(k), it.h ?? definition(k).initialHeight ?? 200);

            rows.push({
                idKey: idKeyStr,
                kind: k,
                cardTitle: useTitle,
                posX: (it.posX !== undefined ? it.posX : applySnapX(40 + i * 20)),
                posY: (it.posY !== undefined ? it.posY : applySnapY(40 + i * 20)),
                w: isNavigationKind(k) ? Math.max(44, safeNumber(it.w, 220)) : Math.max(240, it.w !== undefined ? it.w : 320),
                h: cardHeight,
                startCollapsed: !isNavigationKind(k) && state?.collapsed === true,
                startHeight: isNavigationKind(k) ? 44 : Math.max(Math.min(178, minimumCardHeight(k)), state?.expandedHeight || cardHeight),
                settings: (it.settings || {}),
                spawnDelayRoleMs: (animate ? (Math.min(120, i * spawnStaggerMs)) : 0),
                removing: false
            });
        }

        if (rows.length) cardsModel.append(rows);
        layoutRevision++;
        suppressAutoSave = false;
        if (refreshJumpWidths())
            fixedAny = true;
        dumpWidgetIds("after-applyWidgetsSnapshot");
        if (fixedAny)
            Qt.callLater(function () {
                scheduleAutoSave("fixTitles");
            });
    }

    function applyProfileData(p, knownName) {
        if (!backendManager)
            return false;
        if (!p || !p.settings || p.widgets === undefined)
            return false;
        autoSaveTimer.stop();
        _autoSaveProfileName = "";

        const profileName = (knownName && String(knownName).length) ? String(knownName) : (p.profile && p.profile.name ? String(p.profile.name) : currentProfileName());

        console.log("[WidgetBoard] applyProfileData name=", profileName, "hasSettings=", !!p.settings, "hasWidgets=", !!p.widgets);

        _applyingProfile = true;
        ++_profileRevision;
        // A short YAML file can still create hundreds of items. Latch the
        // choice while the old loader is inactive. Keep a small first load
        // synchronous for the sensor browser's immediate Add to Desktop.
        _incubateDashboard = profileReady && _activeProfileName !== profileName && !!window?.visible;
        editMode = false;
        editModifier = false;
        stopInteraction();
        suppressAutoSave = true;
        closeWidgetContextMenu();
        ctx.close();

        selectedWidgetId = "";
        tidyUndo = [];
        clearAlignmentGuides();
        _activeProfileName = profileName;

        applyDefaultView();

        const w = (p.widgets !== undefined ? p.widgets : null);
        const first = w && _listLen(w) ? w[0] : null;
        dashboardWidget = first?.kind === "HaLovelace" && first.settings?.dashboard === true ? first : null;
        const widgets = isDashboard ? Array.from(w).slice(1) : w;
        if (widgets && _listLen(widgets))
            applyWidgetsSnapshot(widgets, true, p.widgetState);
        else
            cardsModel.clear();

        suppressAutoSave = false;
        _applyingProfile = false;

        recenterView();
        layoutRevision++;
        profileApplied(profileName);
        return (w && _listLen(w) > 0);
    }

    function applyProfileDataWithTransition(p, knownName) {
        if (!p || !p.settings || p.widgets === undefined) {
            profileTransitionRunning = false;
            return;
        }
        _pendingProfileData = p;
        _pendingProfileName = String(knownName);
        if (_exitRunning)
            return;
        const apply = function () {
            applyProfileData(_pendingProfileData, _pendingProfileName);
            _pendingProfileData = null;
            // A large dashboard can still be parsing on a worker.
            profileTransitionRunning = dashboardReader.busy || dashboardLoader.status === Loader.Loading;
        };
        if (cardsModel.count === 0) apply();
        else startExitSequence(apply, true);
    }

    property bool _loadedAfterSplash: false

    function loadAfterSplash() {
        if (_loadedAfterSplash || !backendManager)
            return;
        _loadedAfterSplash = true;
        if (!backendManager.configurationReadable) return;
        const name = currentProfileName();
        applyProfileData(backendManager.loadProfile(name), name);
    }

    Component.onCompleted: {
        if (!deferInitialLoad)
            loadAfterSplash();
    }

    // ---- exit sequence ----
    function startExitSequence(cb, resetAfter) {
        if (_exitRunning) {
            if (!resetAfter) {
                _exitCallback = cb;
                _exitResetAfter = false;
            }
            return;
        }
        _exitRunning = true;
        _exitResetAfter = (resetAfter ? true : false);
        _exitCallback = cb || null;
        _exitPending = 0;
        for (let i = 0; i < cardRepeater.count; ++i)
            if (cardRepeater.itemAt(i)?.item) ++_exitPending;
        exiting = true;

        console.log("[WidgetBoard] startExitSequence pending=", _exitPending);

        if (_exitPending === 0)
            _finishExitSequence();
    }

    function _onCardExitFinished() {
        if (!_exitRunning)
            return;
        _exitPending -= 1;
        if (_exitPending <= 0)
            _finishExitSequence();
    }

    function _finishExitSequence() {
        if (!_exitRunning)
            return;
        _exitRunning = false;
        exitSequenceFinished();

        const cb = _exitCallback;
        const reset = _exitResetAfter;
        _exitCallback = null;
        _exitResetAfter = false;

        if (reset)
            exiting = false;
        if (cb)
            cb();
    }

    function prepareStudio() {
        closeWidgetContextMenu();
        ctx.close();
        inspectorOpen = false;
        editMode = true;
    }
    function selectedCardItem() {
        const index = indexForWidgetId(selectedWidgetId);
        return index >= 0 ? cardRepeater.itemAt(index)?.item ?? null : null;
    }

    function showWidgetMenu(anchor) {
        if (exiting || !profileReady)
            return;
        cancelZoom();
        if (ctx.visible && !ctx.placeAtPointer) {
            ctx.close();
        } else {
            inspectorOpen = false;
            ctx.openFrom(anchor);
        }
    }

    ContextMenu1 {
        id: ctx
        board: board
    }
    GridGlow {
        id: pickerGlow
        objectName: "pickerGridGlow"
        active: !board.exiting && (board.menuGlowIsContext ? !!board.widgetContextMenu && board.widgetContextMenu.glowActive : ctx.glowActive)
    }
    GridGlow {
        id: inspectorGlow
        objectName: "inspectorGridGlow"
        active: board.inspectorGlowActive && !board.exiting
    }
    component PopupLight: GridGlow {
        property var popups: []
        readonly property var current: popups.length ? popups[popups.length - 1] : null
        readonly property rect bounds: current ? current.glowBounds : Qt.rect(0, 0, 0, 0)
        // Keep the last visible footprint while the grid light fades after close.
        property rect footprint: Qt.rect(0, 0, 0, 0)
        onBoundsChanged: if (bounds.width > 0 && bounds.height > 0) footprint = bounds
        active: !!current && !board.exiting
        function addPopup(popup) {
            popups = [...popups.filter(other => other !== popup), popup];
        }
        function removePopup(popup) {
            popups = popups.filter(other => other !== popup);
        }
    }
    PopupLight { id: promptGlow }
    PopupLight { id: dropdownGlow }

    ListModel {
        id: cardsModel
    }

    property point lastClick: Qt.point(0, 0)

    function clearDocumentSettings(settings) {
        for (const field of ["documentRef", "documentTitleTemplate", "documentPage", "documentScale", "documentText"])
            delete settings[field];
    }
    // The file picker runs a nested event loop. A copied or reloaded profile can reuse the ID.
    function documentTarget(id) {
        if (!id || !profileReady || exiting || _applyingProfile || _exitRunning || _activeProfileName !== currentProfileName())
            return null;
        const index = indexForWidgetId(id);
        if (index < 0) return null;
        const item = cardsModel.get(index);
        if (item.removing || item.kind !== "Document") return null;
        return {id: id, revision: _profileRevision, reference: item.settings?.documentRef || ""};
    }
    function attachDocument(id, file, expected = null) {
        if (!file?.reference) return false;
        const current = documentTarget(id);
        if (!current || (expected && (expected.id !== current.id || expected.revision !== current.revision
                || expected.reference !== current.reference))) return false;
        if (!patchWidgetSettings(id, {documentRef: file.reference,
                documentTitleTemplate: false, documentPage: 0, documentScale: 0, documentText: false})) return false;
        updateWidgetTitle(id, file.name, false, true);
        return true;
    }
    function dropDocuments(urls, px, py) {
        if (!profileReady || exiting || _applyingProfile || _exitRunning || _activeProfileName !== currentProfileName()) return 0;
        const room = backendManager.maximumWidgets - cardsModel.count - (isDashboard ? 1 : 0);
        const documents = [];
        for (const url of urls) {
            if (documents.length >= room) {
                showWidgetLimit();
                break;
            }
            const file = backendManager.linkDocument(url);
            if (file.reference) documents.push(file);
        }
        if (!documents.length) return 0;
        cancelZoom();
        const at = Qt.point((px + offsetX) / zoom, (py + offsetY) / zoom);
        const viewWidth = placementWidth();
        const def = definition("Document");
        const w = def.initialWidth, h = def.initialHeight;
        const block = placeAtPoint(at, w, h, documents.length, viewWidth);
        if (!block) return 0;
        let added = 0;
        for (let i = 0; i < documents.length; ++i) {
            const position = {x: block.x + (i % block.columns) * block.dx,
                              y: block.y + Math.floor(i / block.columns) * block.dy};
            const id = appendWidget("Document", position, w, h);
            if (attachDocument(id, documents[i])) ++added;
        }
        if (added) revealWidgetBounds(block, viewWidth);
        return added;
    }
    DropArea {
        id: files
        objectName: "documentDropArea"
        anchors.fill: parent
        enabled: board.profileReady && !board.exiting
        z: 85
        onEntered: drag => {
            if (drag.hasUrls && (drag.supportedActions & Qt.CopyAction)
                    && Array.from(drag.urls).some(url => backendManager.acceptsDocument(url)))
                drag.accept(Qt.CopyAction);
            else drag.accepted = false;
        }
        // Explorer can propose Move for a drag from the same drive.
        onPositionChanged: drag => {
            if (drag.supportedActions & Qt.CopyAction) drag.accept(Qt.CopyAction);
            else drag.accepted = false;
        }
        onDropped: drop => {
            if ((drop.supportedActions & Qt.CopyAction) && board.dropDocuments(drop.urls, drop.x, drop.y))
                drop.accept(Qt.CopyAction);
            else drop.accepted = false;
        }
        Rectangle {
            visible: files.containsDrag
            anchors.fill: parent
            border.color: Theme.accent
            border.width: 2
            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.08)
            Rectangle {
                anchors.centerIn: parent
                width: dropLabel.implicitWidth + 36
                height: 52
                radius: Theme.cardRadius
                color: Theme.surface
                border.color: Theme.accent
                Text {
                    id: dropLabel
                    anchors.centerIn: parent
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSection
                    color: Theme.ink
                    text: qsTr("Drop to add a document viewer")
                }
            }
        }
    }

    function addEntityWidget(installation, entity, worldPosition, inspect, standalone = false) {
        if (exiting || _exitRunning || _applyingProfile)
            return "";
        // Sensor Browser can add while the canvas is still showing its startup animation.
        loadAfterSplash();
        if (isDashboard && !standalone) {
            if (dashboardLoading) {
                widgetLimitReached(qsTr("The dashboard is still loading. Add this entity when its page is visible."));
                return "";
            }
            const binding = dashboardSettings.display;
            if (!dashboardData?.document?.views || dashboardData.error || !binding?.installationId || binding.reviewRequired ||
                    binding.installationId !== installation.id || dashboardView < 0) {
                widgetLimitReached(qsTr("Choose a dashboard for this home or switch to a freeform profile."));
                return "";
            }
            const view = dashboardData.document.views[dashboardView];
            const next = LovelaceEditorLogic.change(dashboardData.document, [],
                {type: "tile", entity: entity.entity_id}, dashboardView, Math.max(0, (view?.sections?.length || 1) - 1));
            const yaml = next ? backendManager.lovelaceYaml(next) : "";
            const error = yaml ? saveLovelace(_activeProfileName, "append", "", dashboardSettings.lovelaceYaml,
                yaml, installation.id, "") : qsTr("Cannot add another card to this view. Choose a different view or profile.");
            if (error) {
                widgetLimitReached(error);
                return "";
            }
            return dashboardWidget.idKey;
        }
        const id = addWidget("HaEntity", undefined, undefined, worldPosition, inspect, entity);
        if (id) {
            patchWidgetSettings(id, {display: EntityBindings.automaticDisplay(installation, entity)});
            updateWidgetTitle(id, entity.name || entity.entity_id, true);
        }
        return id;
    }

    function initialEntityHeight(entity) {
        const domain = entity.domain || entity.entity_id.split(".")[0];
        if (domain === "light") return definition("HaLight").initialHeight;
        if (["sensor", "binary_sensor", "person", "device_tracker", "event"].includes(domain)
                && !entity.capabilities?.length && !entity.actions?.length) {
            const hasDetails = domain === "sensor" && String(entity.state ?? "").trim() !== "" && Number.isFinite(Number(entity.state))
                || Object.keys(entity.attributes || {}).some(key => key !== "unit_of_measurement");
            return hasDetails ? 180 : Math.max(minimumCardHeight("HaEntity"), definition("HaValue").initialHeight);
        }
        if (["switch", "input_boolean", "button", "input_button", "scene"].includes(domain)
                && !(entity.capabilities || []).concat(entity.actions || []).some(action => action.fields?.length)) {
            const kind = domain === "switch" || domain === "input_boolean" ? "HaToggle" : "HaButton";
            return Math.max(minimumCardHeight("HaEntity"), definition(kind).initialHeight);
        }
        return definition("HaEntity").initialHeight;
    }

    function showWidgetLimit() {
        widgetLimitReached(qsTr("This grid has reached its limit of %1 widgets. Remove a widget or choose another profile.").arg(backendManager.maximumWidgets));
    }

    function addWidget(kind, screenX, screenY, worldPosition, inspect, entity) {
        if (!profileReady || _applyingProfile || _exitRunning || _activeProfileName !== currentProfileName())
            return "";
        if (exiting || !definition(kind).view && !definition(kind).page)
            return "";
        if (kind === "HomeMarker" && homeMarkerIdKey().length) {
            centerOnWidgetId(homeMarkerIdKey());
            return homeMarkerIdKey();
        }
        const page = configurationPage(kind);
        if (page.length) {
            openInspector(page);
            return "";
        }
        if (cardsModel.count + (isDashboard ? 1 : 0) >= backendManager.maximumWidgets) {
            showWidgetLimit();
            return "";
        }
        const baseW = kind === "JumpLink" ? measuredJumpWidth(qsTr("Choose destination")) : kind === "HomeMarker" ? measuredJumpWidth(qsTr("Home")) : definition(kind).initialWidth || 320;
        const baseH = kind === "HaEntity" && entity ? initialEntityHeight(entity)
            : isNavigationKind(kind) ? 44 : definition(kind).initialHeight || 200;
        const openEditor = inspect !== false && !!definition(kind).editor;
        const viewWidth = placementWidth(openEditor);
        let spawn;
        if (worldPosition || screenX !== undefined || screenY !== undefined) {
            const point = Qt.point(safeNumber(worldPosition?.x, (offsetX + safeNumber(screenX, 32)) / zoom),
                                   safeNumber(worldPosition?.y, (offsetY + safeNumber(screenY, 32)) / zoom));
            spawn = placeAtPoint(point, baseW, baseH, 1, viewWidth);
            if (!spawn) return "";
        } else {
            spawn = BoardLayout.openPosition(getWidgetsSnapshot(true), viewportForLayout(viewWidth),
                                             baseW, baseH, snapToGrid ? gridSize : 0);
        }
        const newId = appendWidget(kind, spawn, baseW, baseH);
        if (inspect !== false)
            selectWidget(newId);
        revealWidgetBounds({x: spawn.x, y: spawn.y, width: baseW, height: baseH}, viewWidth);
        if (openEditor)
            openInspector("widget", newId);
        return newId;
    }

    function appendWidget(kind, spawn, baseW, baseH) {
        const newId = _newIdKey();
        const number = _nextIndexForKind(kind);
        cardsModel.append({
            idKey: newId,
            kind: kind,
            cardTitle: _defaultTitleForKind(kind) + (number > 1 ? " " + number : ""),
            posX: worldCoordinate(spawn.x),
            posY: worldCoordinate(spawn.y),
            w: baseW,
            h: baseH,
            startCollapsed: false,
            startHeight: baseH,
            settings: {},
            spawnDelayRoleMs: 0,
            removing: false
        });
        tidyUndo = [];
        layoutRevision++;
        scheduleAutoSave("addWidget");
        return newId;
    }

    // Shader grid
    ShaderEffect {
        id: grid
        objectName: "boardGrid"
        z: -200
        anchors.fill: parent

        property real u_zoom: board.zoom
        property real u_offsetX: board.offsetX
        property real u_offsetY: board.offsetY
        property real u_gridSize: board.gridSize
        property real u_dpr: (board.window && board.window.devicePixelRatio > 0) ? board.window.devicePixelRatio : 1.0
        property size u_viewSize: Qt.size(width, height)

        // grid colors (RGBA)
        property vector4d u_bgColor: Qt.vector4d(board.gridBgColor.r, board.gridBgColor.g, board.gridBgColor.b, board.gridBgColor.a)
        property vector4d u_minorColor: Qt.vector4d(board.gridMinorColor.r, board.gridMinorColor.g, board.gridMinorColor.b, board.gridMinorColor.a * 0.4)
        property vector4d u_majorColor: Qt.vector4d(board.gridMajorColor.r, board.gridMajorColor.g, board.gridMajorColor.b, board.gridMajorColor.a * 0.58)

        property vector4d u_windowRect: {
            const rect = board.Window.window && board.Window.window.mainWindowGlow !== undefined
                ? board.Window.window.mainWindowGlow : Qt.rect(0, 0, 0, 0);
            return Qt.vector4d(rect.x, rect.y, rect.width, rect.height);
        }
        property vector4d u_windowLight: Qt.vector4d(board.accentColor.r, board.accentColor.g, board.accentColor.b, u_windowRect.z > 0 ? 0.8 : 0)
        property real u_screenGlowRadius: board.dragGlowRadius * board.zoom
        property real u_edit: board.editReveal
        property vector4d u_dragRect: Qt.vector4d(board.dragRect.x, board.dragRect.y, board.dragRect.width, board.dragRect.height)
        property vector4d u_dragLight: Qt.vector4d(board.dragLightColor.r, board.dragLightColor.g, board.dragLightColor.b, board.dragGlow)
        property real u_dragRadius: board.dragGlowRadius * board.dragGlowSpread
        readonly property rect menuRect: board.menuGlowIsContext ? board.widgetMenuGlowRect : ctx.glowRect
        property vector4d u_menuRect: Qt.vector4d(menuRect.x, menuRect.y, menuRect.width, menuRect.height)
        property vector4d u_menuLight: Qt.vector4d(board.accentColor.r, board.accentColor.g, board.accentColor.b, pickerGlow.strength)
        property real u_menuRadius: u_screenGlowRadius * pickerGlow.spread
        property vector4d u_panelRect: Qt.vector4d(board.inspectorGlowRect.x, board.inspectorGlowRect.y, board.inspectorGlowRect.width, board.inspectorGlowRect.height)
        property vector4d u_panelLight: Qt.vector4d(board.accentColor.r, board.accentColor.g, board.accentColor.b, inspectorGlow.strength)
        property real u_panelRadius: u_screenGlowRadius * inspectorGlow.spread
        property vector4d u_promptRect: Qt.vector4d(promptGlow.footprint.x, promptGlow.footprint.y, promptGlow.footprint.width, promptGlow.footprint.height)
        property vector4d u_dropdownRect: Qt.vector4d(dropdownGlow.footprint.x, dropdownGlow.footprint.y, dropdownGlow.footprint.width, dropdownGlow.footprint.height)
        property vector2d u_promptGlow: Qt.vector2d(promptGlow.strength, u_screenGlowRadius * promptGlow.spread)
        property vector2d u_dropdownGlow: Qt.vector2d(dropdownGlow.strength, u_screenGlowRadius * dropdownGlow.spread)

        vertexShader: "qrc:/what/desktop/shaders/grid.vert.qsb"
        fragmentShader: "qrc:/what/desktop/shaders/grid.frag.qsb"
    }

    // World layer
    Item {
        id: world
        objectName: "world"
        enabled: !board.exiting
        z: board.isDashboard ? 11 : 0
        x: -board.offsetX
        y: -board.offsetY
        scale: board.zoom
        transformOrigin: Item.TopLeft
        width: board.width
        height: board.height


        Repeater {
            id: cardRepeater
            model: cardsModel
            onItemRemoved: function (index, slot) { slot.item?.cancelPendingBody(); }
            delegate: Loader {
                id: slot
                required property string idKey
                required property string kind
                required property string cardTitle
                required property real posX
                required property real posY
                required property real w
                required property real h
                required property bool startCollapsed
                required property real startHeight
                required property var settings
                required property int spawnDelayRoleMs
                required property bool removing
                required property int index
                property var sessionState: null
                readonly property bool near: board.nearViewport(posX, posY, w, startCollapsed ? 38 : startHeight)
                active: false
                function approach() {
                    if (!active && near && !board.exiting && !removing) active = true;
                }
                onNearChanged: approach()
                Component.onCompleted: approach()
                sourceComponent: WidgetCard {
                    id: widgetCard
                    readonly property var host: slot
                    readonly property string idKey: host.idKey
                    readonly property string kind: host.kind
                    readonly property string cardTitle: host.cardTitle
                    readonly property real posX: host.posX
                    readonly property real posY: host.posY
                    readonly property real w: host.w
                    readonly property real h: host.h
                    readonly property bool startCollapsed: host.startCollapsed
                    readonly property real startHeight: host.startHeight
                    readonly property var settings: host.settings
                    readonly property int spawnDelayRoleMs: host.spawnDelayRoleMs
                    readonly property bool removing: host.removing
                    readonly property int index: host.index
                    initiallyCollapsed: startCollapsed
                    initialExpandedHeight: startHeight
                    readonly property var displaySettings: templateSet.values
                    // Keep the preload margin for delegates, never for live feeds.
                    readonly property bool live: inViewport && board.nearViewport(x, y, width, height, 0)
                        && board.visible && !board.exiting && !removing && !!board.window?.visible
                        && board.window.visibility !== Window.Minimized
                    WidgetTemplateSet {
                        id: templateSet
                        kind: widgetCard.kind
                        settings: widgetCard.settings || ({})
                        nameSource: widgetCard.cardTitle
                        bridge: backendManager.homeAssistant
                        cardVisible: widgetCard.visible
                        collapsed: widgetCard.collapsed
                        watching: widgetCard.live
                    }
                    visible: inViewport && (board.editing || templateSet.showCard)
                    caption: String(displaySettings?.caption ?? "")
                    objectName: "card-" + String(idKey)
                    accent: board.accentColor
                    viewZoom: board.zoom
                    viewport: board
                    onExpanding: board.revealGrowingCard(widgetCard)
                    onExpansionFinished: board.scheduleAutoSave("expandWidget")
                    onInteractionStarted: {
                        board.cancelZoom();
                        board.interactionCard = widgetCard;
                    }
                    onInteractionEnded: {
                        if (board.interactionCard === widgetCard)
                            board.interactionCard = null;
                        board.scheduleAutoSave("edgePan");
                    }
                    inViewport: board.nearViewport(x, y, width, height)
                    selected: board.selectedWidgetId === idKey
                    onSelectedRequested: board.selectWidget(idKey)
                    editable: board.editing
                    onInspectRequested: { board.editMode = true; board.openInspector("widget", idKey); }
                    onLiveMoved: (nx, ny) => board.showAlignmentGuides(idKey, nx, ny, width, height)
                    onDragStarted: board.showAlignmentGuides(idKey, x, y, width, height)
                    onDragEnded: board.finishWidgetDrag(idKey, x, y, width, height)
                    placementConfirmed: board.placementHolding && board.placedWidgetId === idKey
                    compactNavigation: board.isNavigationKind(kind)
                    minimumCardHeight: board.minimumCardHeight(kind)
                    autoWidth: board.isNavigationKind(kind)
                    iconOnly: compactNavigation && !!settings && settings.iconOnly === true
                    shortcutLabel: {
                        const revision = board.layoutRevision;
                        if (Templates.expression(cardTitle)) return title;
                        if (kind === "HomeMarker" && Templates.expression(settings?.label))
                            return String(templateSet.resolved("label", qsTr("Home")));
                        return kind === "JumpLink" ? board.jumpLabelFor(idKey) : kind === "HomeMarker" ? board.homeLabelFor(idKey) : cardTitle;
                    }
                    onActivated: {
                        if (kind === "HomeMarker") {
                            const home = contentLoader.item as HomeMarkerWidget;
                            if (home)
                                home.activate();
                        } else {
                            const shortcut = contentLoader.item as JumpLinkWidget;
                            if (shortcut)
                                shortcut.activate();
                        }
                    }
                    modelId: idKey
                    readonly property var entityTile: contentLoader.item && "homeName" in contentLoader.item ? contentLoader.item : null
                    readonly property var savedSource: settings?.display?.entityId || kind === "HaLovelace"
                        ? settings?.display : settings?.action
                    title: Templates.literalTitle(kind, settings) ? cardTitle
                        : Templates.expression(cardTitle) ? String(templateSet.resolved("name", board.definition(kind).title || kind))
                        : board.followsEntityName(kind, cardTitle, settings)
                        ? entityTile?.entityName || savedSource?.entityName || cardTitle : cardTitle
                    homeLabel: entityTile?.homeName || (savedSource?.entityId ? EntityBindings.homeLabel(backendManager.homeAssistant, savedSource) : "")
                    // Keep the actual installation even when the reading is supplied by this PC.
                    readonly property string sourceId: savedSource?.installationId || ""
                    readonly property int homeIndex: sourceId ? board.homes.findIndex(site => site.id === sourceId) : -1
                    sourceLabel: homeIndex >= 0 ? board.homes[homeIndex].displayName
                        : homeLabel || savedSource?.installationName || (sourceId ? qsTr("Unpaired") : "")
                    showSource: !!sourceLabel && (board.homes.length !== 1 || homeIndex < 0 || editable || entityTile?.separateTarget === true)
                    sourceIndex: board.homes.length > 1 ? homeIndex + 1 : 0
                    iconName: displaySettings?.icon || board.defaultWidgetIcon(kind, displaySettings)
                    iconColor: Theme.widgetIconColor(displaySettings)
                    x: posX
                    y: posY
                    readonly property real shortcutWidth: compactNavigation && !iconOnly
                        ? board.measuredJumpWidth(shortcutLabel) : 44
                    width: compactNavigation ? shortcutWidth : w
                    height: h
                    onHChanged: if (h > 0)
                        applyExpandedHeight(h)

                    // Save live state before the shell leaves the viewport.
                    onExpandedHeightChanged: if (stateReady && !board._applyingProfile && index >= 0)
                        cardsModel.setProperty(index, "startHeight", expandedHeight)
                    onCollapsedChanged: if (stateReady && !board._applyingProfile && index >= 0) {
                        cardsModel.setProperty(index, "startCollapsed", collapsed);
                        board.layoutRevision++;
                        board.scheduleAutoSave("collapseWidget");
                    }

                    pickMode: world.boardRef.linkPicking
                    pickBoard: world.boardRef
                    pickIdKey: idKey

                    animateIn: Theme.menuAnimations
                    spawnDelayMs: (spawnDelayRoleMs !== undefined ? spawnDelayRoleMs : 0)
                    spawnDurationMs: world.boardRef.spawnDurationMs

                    exitRequested: world.boardRef.exiting || (removing === true)
                    exitDelayMs: world.boardRef.exiting ? Math.min(120, (cardsModel.count - 1 - index) * world.boardRef.exitStaggerMs) : 0
                    exitDurationMs: world.boardRef.exitDurationMs

                    onCloseRequested: world.boardRef.requestRemoveWidget(String(idKey))

                    onMoved: function (nx, ny) {
                        const r = world.boardRef._persistCardMoved(String(idKey), nx, ny);
                        if (r) {
                            x = Qt.binding(() => posX);
                            y = Qt.binding(() => posY);
                        }
                    }

                    onResized: function (nw, nh) {
                        const r = world.boardRef._persistCardResized(String(idKey), nw, nh);
                        if (r) {
                            width = Qt.binding(() => w);
                            height = Qt.binding(() => h);
                        }
                    }

                    onExitFinished: {
                        if (world.boardRef._exitRunning) {
                            world.cardExitFinished();
                            return;
                        }
                        if (removing === true) {
                            world.boardRef._finalizeWidgetRemoval(String(idKey));
                        }
                    }

                    readonly property var sessionState: contentLoader.item?.sessionState ?? null
                    function cancelPendingBody() {
                        // A queued component load outlives the shell until its Loader is destroyed.
                        if (contentLoader.status === Loader.Loading)
                            contentLoader.source = "";
                    }
                    readonly property bool canPark: !host.near && !inViewport && !interacting
                        && !exitRequested && !contentLoader.item?.retainOffscreen
                    onCanParkChanged: board.parkCard(host, canPark)
                    Component.onDestruction: board.parkedCards.delete(host)

                    content: Loader {
                        id: contentLoader
                        objectName: "widgetContent"
                        anchors.fill: parent
                        active: false
                        asynchronous: true
                        source: Qt.resolvedUrl(board.definition(widgetCard.kind).view || "widgets/MissingWidget.qml")

                        // Collapsed cards keep their body while the shell is resident.
                        function loadIfVisible() {
                            if (widgetCard.inViewport && !widgetCard.collapsed)
                                active = true;
                        }
                        Component.onCompleted: loadIfVisible()
                        Connections {
                            target: widgetCard
                            function onInViewportChanged() {
                                contentLoader.loadIfVisible();
                            }
                            function onCollapsedChanged() {
                                contentLoader.loadIfVisible();
                            }
                        }

                        onLoaded: {
                            if (status !== Loader.Ready || !item)
                                return;
                            if ("definition" in item)
                                item.definition = Qt.binding(() => board.definition(widgetCard.kind));
                            if ("activeOnBoard" in item)
                                item.activeOnBoard = Qt.binding(() => widgetCard.live && widgetCard.visible && !widgetCard.collapsed);
                            if ("inCard" in item)
                                item.inCard = true;
                            if ("board" in item)
                                item.board = world.boardRef;
                            if ("widgetIdKey" in item)
                                item.widgetIdKey = String(idKey);
                            if (widgetCard.compactNavigation && "label" in item)
                                item.label = Qt.binding(() => widgetCard.shortcutLabel);
                            if ("widgetSettings" in item) {
                                item.widgetSettings = Qt.binding(() => widgetCard.displaySettings || ({}));
                            }
                            if (widgetCard.host.sessionState && typeof item.restoreSessionState === "function") {
                                item.restoreSessionState(widgetCard.host.sessionState);
                                widgetCard.host.sessionState = null;
                            }
                        }
                    }
                }
            }
        }

        property var boardRef: board
        function cardExitFinished() {
            board._onCardExitFinished();
        }

    }

    Rectangle {
        objectName: "verticalDragGuide"
        z: -20
        visible: board.activeAlignment.x !== null
        x: board.activeAlignment.x !== null ? board.activeAlignment.x * board.zoom - board.offsetX : 0
        width: 1
        height: board.height
        color: board.accentColor
        opacity: 0.35
    }
    Rectangle {
        objectName: "horizontalDragGuide"
        z: -20
        visible: board.activeAlignment.y !== null
        y: board.activeAlignment.y !== null ? board.activeAlignment.y * board.zoom - board.offsetY : 0
        height: 1
        width: board.width
        color: board.accentColor
        opacity: 0.35
    }

    DragHandler {
        target: null
        acceptedButtons: Qt.LeftButton
        acceptedModifiers: Qt.ShiftModifier
        enabled: !board.exiting
        onTranslationChanged: delta => board.panBy(-delta.x, -delta.y)
    }
    DragHandler {
        target: null
        acceptedButtons: Qt.MiddleButton
        enabled: !board.exiting
        onTranslationChanged: delta => board.panBy(-delta.x, -delta.y)
    }

    Loader {
        id: hud
        objectName: "performanceOverlay"
        property var owner: board
        property point position: Qt.point(16, board.height - height - 16)
        active: board.performancePinned
        visible: active
        z: 90
        width: Math.max(0, Math.min(344, board.width - 16))
        height: Math.max(0, Math.min(378, board.height - 16))
        x: Math.max(0, Math.min(board.width - width, position.x))
        y: Math.max(0, Math.min(board.height - height, position.y))
        sourceComponent: Rectangle {
            color: Theme.surface
            border.color: Theme.outlineStrong
            radius: Theme.cornerRadius
            clip: true
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onWheel: wheel => wheel.accepted = true
            }
            MouseArea {
                objectName: "performanceOverlayHandle"
                anchors { top: parent.top; left: parent.left; right: closeHud.left }
                height: 36
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point grabbed
                onPressed: mouse => grabbed = Qt.point(mouse.x, mouse.y)
                onPositionChanged: mouse => {
                    if (pressed)
                        hud.position = mapToItem(hud.owner, mouse.x - grabbed.x, mouse.y - grabbed.y)
                }
                Text {
                    anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                    text: qsTr("Desktop performance")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                    color: Theme.secondary
                }
            }
            QuietButton {
                id: closeHud
                objectName: "closePerformanceOverlay"
                anchors { top: parent.top; topMargin: 4; right: parent.right; rightMargin: 4 }
                compact: true
                glyph: "close"
                text: qsTr("Close performance overlay")
                ToolTip.text: text
                onClicked: hud.owner.performancePinned = false
            }
            HUDPerformanceWidget {
                anchors.margins: 12
                anchors.topMargin: 36
                board: hud.owner
                floating: true
            }
        }
    }

    Loader {
        id: dashboardLoader
        anchors.fill: parent
        anchors.topMargin: dashboardReview.visible ? dashboardReview.height + 8 : 0
        z: 10
        readonly property bool hasViews: board.isDashboard && !!board.dashboardData?.document?.views
        readonly property bool canRun: board.visible && !!board.window?.visible
            && board.window.visibility !== Window.Minimized && !board.exiting
        // A hidden window can stop advancing incubation. Cancel partial roots
        // but keep a finished dashboard's page, focus and navigation history.
        property bool mounted: false
        active: !board._applyingProfile && hasViews && (!asynchronous || canRun || mounted)
        asynchronous: board._incubateDashboard || (board.dashboardSettings.lovelaceYaml?.length ?? 0) > 16384
        visible: status === Loader.Ready
        enabled: visible
        onStatusChanged: {
            mounted = status === Loader.Ready;
            if (!board._applyingProfile && !board._exitRunning && !dashboardReader.busy
                && (mounted || status === Loader.Error || !canRun))
                board.profileTransitionRunning = false;
        }
        property var owner: board
        sourceComponent: LovelaceDashboard {
            canvasBoard: dashboardLoader.owner
            board: canvasBoard
            document: board.dashboardData?.document || ({views: []})
            expandedViews: board.dashboardData?.expandedViews || null
            dashboardPath: typeof board.dashboardSettings.dashboardPath === "string" ? board.dashboardSettings.dashboardPath : ""
            installationId: board.dashboardSettings.display?.installationId || ""
            reviewRequired: !!board.dashboardSettings.display?.reviewRequired || !installationId
            live: visible && dashboardLoader.canRun && board.enabled && !!installationId
            onEditCard: path => board.openLovelace("edit", "", path)
        }
    }
    QuietButton {
        id: dashboardReview
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 4
        z: 12
        visible: dashboardLoader.active && (!board.dashboardSettings.display?.installationId ||
            !!board.dashboardSettings.display?.reviewRequired)
        text: qsTr("Review dashboard and choose a home")
        onClicked: board.openLovelace("dashboard")
    }
    ActionButton {
        z: 11
        anchors.centerIn: parent
        visible: board.isDashboard && dashboardLoader.status !== Loader.Ready
        enabled: !dashboardReader.busy && dashboardLoader.status !== Loader.Loading
        text: !enabled ? qsTr("Loading dashboard…") : qsTr("Repair dashboard YAML")
        onClicked: board.openLovelace("dashboard")
    }
    MouseArea {
        id: panArea
        z: -100
        anchors.fill: parent
        // Imported profiles use the same wheel and drag handlers. Their cards
        // own clicks, including context actions, instead of the freeform menu.
        acceptedButtons: board.isDashboard ? Qt.NoButton : Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        hoverEnabled: !board.isDashboard
        enabled: !board.exiting

        property bool panning: false
        property real lx: 0
        property real ly: 0

        onPressed: function (m) {
            if (board.linkPicking && m.button === Qt.RightButton) {
                board.cancelLinkPick();
                m.accepted = true;
                return;
            }

            board.cancelZoom();

            if (m.button === Qt.RightButton) {
                if (!board.profileReady) return;
                lastClick = Qt.point(m.x, m.y);
                ctx.popup(m.x, m.y);
                m.accepted = true;
            } else if (m.button === Qt.MiddleButton || (m.modifiers & Qt.ShiftModifier)) {
                board.selectWidget("");
                panning = true;
                lx = m.x;
                ly = m.y;
                m.accepted = true;
            }
        }

        onPositionChanged: function (m) {
            if (!panning)
                return;
            panBy(-(m.x - lx), -(m.y - ly));
            lx = m.x;
            ly = m.y;
        }

        onReleased: function () {
            panning = false;
        }
        onCanceled: panning = false

        onWheel: function (w) {
            if (!(w.modifiers & Qt.ControlModifier)) {
                const pixels = w.pixelDelta;
                const precise = !!(pixels && (pixels.x || pixels.y));
                const dx = precise ? -pixels.x : -w.angleDelta.x / 2;
                const dy = precise ? -pixels.y : -w.angleDelta.y / 2;
                if (!dx && (w.modifiers & Qt.ShiftModifier))
                    board.queueWheelPan(dy, 0, precise);
                else
                    board.queueWheelPan(dx, dy, precise);
                w.accepted = true;
                return;
            }
            let dy = (w.angleDelta && w.angleDelta.y !== undefined) ? w.angleDelta.y : 0;
            if (dy === 0 && w.pixelDelta && w.pixelDelta.y !== undefined)
                dy = w.pixelDelta.y;
            if (dy === 0) {
                w.accepted = true;
                return;
            }

            dy = dy * Math.max(0.05, board.zoomSensitivity);

            if (board.zoomCoalesceWheel) {
                board.queueWheelZoom(dy, w.x, w.y);
                w.accepted = true;
                return;
            }

            const base = Math.pow(1.1, 1.0 / 120.0);
            const factor = Math.pow(base, dy);
            board.wheelZoomImmediateAt(factor, w.x, w.y);
            w.accepted = true;
        }
    }
}
