import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../controls"
import "Bindings.js" as Bindings
import "controls/EntityPresentation.js" as Presentation
import "../../TemplateFields.js" as Templates

Item {
    id: tile
    property var board: null
    property string widgetIdKey: ""
    property var widgetSettings: ({})
    property var definition: ({})
    property bool activeOnBoard: false
    property bool inCard: false
    property bool showCameraPreview: true
    readonly property string entityName: displayRow.name || sourceBinding.entityName || ""
    readonly property string homeName: displayRow.local ? qsTr("WHAT Windows · This PC") : displayFeed.installation.displayName || sourceBinding.installationName || ""
    readonly property bool editsDisplayedState: !!sourceBinding.entityId && !sourceBinding.attribute
        && sourceBinding.entityId === actionBinding.entityId && sourceBinding.installationId === actionBinding.installationId
    readonly property bool glanceBody: ["controls/ToggleTile.qml", "readings/ValueTile.qml"].includes(bodyPath)
    readonly property bool compactBody: ["controls/SliderTile.qml", "controls/SelectTile.qml", "controls/InputTile.qml",
        "controls/ButtonTile.qml", "controls/ToggleTile.qml", "readings/ValueTile.qml"].includes(bodyPath)
    property var bridge: typeof backendManager !== "undefined" ? backendManager.homeAssistant : null
    property var iconLibrary: typeof backendManager !== "undefined" ? backendManager.iconLibrary : null
    readonly property var displayBinding: widgetSettings.display || ({})
    readonly property bool automaticEntity: definition.kind === "HaEntity"
    readonly property bool singleEntity: automaticEntity || (definition.kind === "HaLight" && !Bindings.legacyLight(widgetSettings))
    readonly property bool automaticLight: singleEntity && (definition.kind === "HaLight" || displayRow.domain === "light")
    readonly property var actionBinding: singleEntity ? displayBinding : widgetSettings.action || ({})
    readonly property var sourceBinding: displayBinding.entityId ? displayBinding : actionBinding
    readonly property var displayRow: displayFeed.row
    readonly property bool historyAccessible: displayFeed.online && !!displayRow.domain
        && (hasReading || ["sensor", "number", "input_number", "counter"].includes(displayRow.domain))
    readonly property var actionRow: singleEntity ? displayRow : actionFeed.row
    readonly property bool separateTarget: !!definition.control && !!displayBinding.entityId && !!actionBinding.entityId
        && (displayBinding.installationId !== actionBinding.installationId
            || (displayBinding.registryId && actionBinding.registryId
                ? displayBinding.registryId !== actionBinding.registryId : displayBinding.entityId !== actionBinding.entityId))
    readonly property string actionTargetName: [actionFeed.installation.displayName || actionBinding.installationName || actionBinding.installationId,
        actionRow.name || actionBinding.entityName || actionBinding.entityId].filter(Boolean).join(" · ")
    signal actionCompleted(bool ok)
    readonly property var entityCapabilities: {
        const grants = actionRow.actions || [];
        const features = actionRow.capabilities || [];
        if (!features.length) return grants;
        if (!grants.length) return features;
        const all = new Map();
        for (const entry of [...features, ...grants]) all.set(JSON.stringify([entry.id, Bindings.variant(entry)]), entry);
        return Array.from(all.values());
    }
    readonly property string detailBody: {
        if (!automaticEntity) return "";
        switch (displayRow.domain) {
        case "image": case "camera": return showCameraPreview ? "details/CameraTile.qml" : "";
        case "calendar": return "details/CalendarTile.qml";
        case "group": return "details/GroupTile.qml";
        case "weather": return "details/ForecastTile.qml";
        case "todo": return "details/TodoTile.qml";
        default: return "";
        }
    }
    readonly property string bodyPath: {
        if (definition.body === "details/HistoryTile.qml" && widgetSettings.graph)
            return "details/GraphView.qml";
        if (automaticLight) return "controls/LightTile.qml";
        if (definition.kind === "HaLight") return "controls/DeviceTile.qml";
        if (controlledFieldChanged) return "controls/ButtonTile.qml";
        if (!automaticEntity) return definition.body || "";
        if (!displayRow.entity_id) return "";
        if (entityCapabilities.length || (inCard && displayRow.domain === "cover"
                && widgetSettings.presentation?._whatBlind === true)) return "controls/EntityControls.qml";
        return detailBody ? "" : "readings/EntityStateTile.qml";
    }
    readonly property var lightActions: automaticLight && actionRow.domain === "light"
        ? (actionRow.actions || []).filter(action => ["light.turn_on", "light.turn_off", "light.toggle", "light.set_effect"].includes(action.id)) : []
    readonly property var value: Bindings.attributeValue(displayRow, sourceBinding)
    readonly property string valueText: {
        const reading = Bindings.readable(value, widgetSettings.decimals, displayRow);
        return reading + (displayRow.unit && !sourceBinding.attribute ? " " + displayRow.unit : "");
    }
    readonly property bool hasReading: (displayFeed.online || displayRow.local === true) && displayRow.available !== false
        && value !== undefined && value !== null && typeof value !== "object"
        && !["", "unknown", "unavailable", "NaN"].includes(String(value).trim())
    readonly property bool tooManyTemplates: !singleEntity && !!bridge
        && Object.values(actionBinding.data || {}).filter(Templates.expression).length > bridge.maximumActionTemplates
    readonly property var revisedAction: !singleEntity ? Bindings.revisedAction(actionRow, actionBinding, Templates.expression, definition) : null
    readonly property bool controlledFieldChanged: !!revisedAction && Bindings.fieldChanged(revisedAction, actionBinding, definition.filter)
    readonly property string actionStatus: {
        if (tooManyTemplates) return qsTr("Use at most %1 action templates. Other fields can use literal values.").arg(bridge.maximumActionTemplates)
        if (!definition.control) return "";
        if (reviewing && inputConflict) return inputConflict;
        if (singleEntity) {
            if (actionBinding.reviewRequired && (automaticLight || entityCapabilities.length))
                return automaticLight ? qsTr("Select this light again to enable controls on this imported widget.")
                                      : qsTr("Select this entity again to enable controls on this imported widget.");
            return !statusText && !actionRow.actions?.length && (automaticLight || entityCapabilities.length)
                    ? qsTr("View only") : "";
        }
        if (actionBinding.reviewRequired) return qsTr("Review imported action in widget properties.");
        if (!actionBinding.entityId) return displayBinding.entityId && !statusText ? qsTr("Display only · No action selected") : "";
        if (!actionBinding.installationId) return qsTr("Choose an installation for this action.");
        if (!actionFeed.online) return qsTr("Action target offline or Desktop sharing unavailable.");
        if (!actionRow.entity_id || actionRow.available === false) return actionRow.message || qsTr("Action target unavailable.");
        if (!actionRow.actions?.length && actionRow.capabilities?.length) return qsTr("View only");
        if (!actionBinding.service) return qsTr("Choose an action in widget properties.");
        if (!descriptor.id) return qsTr("This action is unavailable in this home.");
        if (reviewing && !valid)
            return qsTr("Check the action inputs. A value is missing or invalid.");
        if (revisedAction && !reviewing && !pending && !feedback) return qsTr("Action inputs changed. Review them before running.");
        return "";
    }
    readonly property bool canAct: activeOnBoard && board && !board.editing && (singleEntity ? displayFeed.online : actionFeed.online)
        && !!actionBinding.installationId && !actionBinding.reviewRequired && !tooManyTemplates
        && (singleEntity ? actionRow.available === true && !!actionRow.actions?.length && (!automaticLight || hasReading) : !!descriptor.id) && !pending
        && actionRow.available !== false
    readonly property var descriptor: revisedAction || (actionRow.actions || []).find(action => Bindings.matchesAction(action, actionBinding)) || ({})
    readonly property var primaryField: controlledFieldChanged ? ({}) : (descriptor.fields || []).find(field => field.name === actionBinding.field) || Bindings.actionField(definition.filter, descriptor) || ({})
    // Keep a draft while its own row is offscreen. If the same YAML name
    // later belongs to another device, invalidate every pending interaction.
    signal targetInvalidated()
    readonly property string actionKey: Bindings.key(actionBinding)
    property var observedActionTarget: null
    // A missing offscreen row is a pause. Only a live update can tell us
    // the home withdrew its controls, even for the same registry entry.
    property bool actionsWithheld: false
    readonly property var observedRegistry: observedActionTarget?.key === actionKey ? observedActionTarget.registry : null
    readonly property string configuredAction: JSON.stringify([actionKey,
        actionBinding.registryId || observedRegistry, actionBinding.service || "",
        actionBinding.variant || "", actionBinding.field || "", actionBinding.reviewRequired || false])
    // A grant change clears private edits without replacing the visible control.
    readonly property string actionContext: actionsWithheld ? "" : configuredAction
    // Retire the old controls before a release can activate the new target.
    // Named controls also need to keep their instances through review changes.
    readonly property string controlContext: automaticEntity ? configuredAction : JSON.stringify([actionKey, observedRegistry])
    property string renderedContext: ""
    property string pending: ""
    readonly property bool retainOffscreen: !!pending || reviewing || !!bodyLoader.item?.hasDraft
    readonly property var lightIntent: confirmations.light
    property string actionFeedback: ""
    property bool actionFailed: false
    // The live row and its editors disappear while hidden. Only keep unsubmitted,
    // non-secret fields in this widget's in-memory session, never in the layout.
    property var inputDrafts: ({})
    property var submittedInput: null
    function editInput(key, action, name, value) {
        const field = (action.fields || []).find(entry => entry.name === name);
        if (!canAct || !field || Bindings.secret(field)) return;
        const draft = Object.assign({}, inputDrafts[key], {[name]: value});
        inputDrafts = Object.assign({}, inputDrafts, {[key]: draft});
    }
    onActionCompleted: ok => {
        if (ok && submittedInput && inputDrafts[submittedInput.key] === submittedInput.draft) {
            const next = Object.assign({}, inputDrafts);
            delete next[submittedInput.key];
            inputDrafts = next;
        }
        submittedInput = null;
    }
    // A parked widget may be recreated before the new subscription replies.
    // Do not show cached feedback or drafts until the same row is confirmed.
    property var awaitingSession: null
    readonly property var sessionState: awaitingSession || (!pending && (actionFeedback || Object.keys(inputDrafts).length)
        ? {key: actionKey, context: actionContext, feedback: actionFeedback, failed: actionFailed, drafts: inputDrafts,
           requireGrant: !!actionBinding.registryId || observedRegistry !== null} : null)
    function restoreSessionState(saved) {
        if (!saved || pending || saved.key !== actionKey) return;
        if (saved.requireGrant && !actionRow.actions?.length) {
            if (!actionRow.entity_id && !actionRow.registry_id && actionRow.available !== false)
                awaitingSession = saved;
            return;
        }
        if (saved.context !== actionContext) return;
        actionFeedback = saved.feedback;
        actionFailed = saved.failed;
        inputDrafts = saved.drafts || {};
    }
    readonly property bool failed: actionFailed || confirmations.overdue
    readonly property string feedback: !actionFailed && confirmations.overdue
        ? (automaticLight ? qsTr("Light hasn’t confirmed the change. Showing its reported state.")
                          : qsTr("Home Assistant hasn’t confirmed the change. Showing its reported value.")) : actionFeedback
    property var staged: ({})
    property var requested: ({})
    property bool showOptionalFields: false
    property bool reviewing: false
    property var shownAction: ({})
    readonly property var missingFields: (shownAction.fields || []).filter(field => showOptionalFields || Bindings.secret(field) || (field.required && Bindings.actionValue(requested, field.name) === undefined))
    readonly property string inputConflict: Bindings.actionConflict(shownAction.id, staged)
    readonly property bool valid: !inputConflict && (shownAction.fields || []).every(field => {
        const value = Bindings.actionValue(staged, field.name);
        if (value === undefined) return !field.required;
        return savedTemplate(field, value) || Bindings.validActionValue(field, value, shownAction.id);
    })
    function resetInput() {
        reviewing = false;
        showOptionalFields = false;
        staged = {}; requested = {}; shownAction = {};
    }
    function savedTemplate(field, value) {
        return !Bindings.secret(field) && Templates.expression(value)
            && Bindings.actionValue(requested, field.name) === value && Bindings.actionValue(actionBinding.data, field.name) === value;
    }
    signal syncRenderedContextRequested()
    onSyncRenderedContextRequested: syncRenderedContext()
    function syncRenderedContext() { renderedContext = controlContext; }
    onActionContextChanged: {
        awaitingSession = null;
        inputDrafts = {}; submittedInput = null;
        resetInput(); confirmations.clear(); pending = ""; actionFeedback = ""; actionFailed = false;
    }
    onControlContextChanged: Qt.callLater(syncRenderedContextRequested)
    Component.onCompleted: syncRenderedContext()
    onCanActChanged: if (!canAct) resetInput()
    onActionRowChanged: {
        const saved = awaitingSession;
        if (actionRow.entity_id && actionRow.entity_id === actionBinding.entityId && !actionBinding.registryId) {
            const previous = observedRegistry;
            const registry = actionRow.registry_id || "";
            if (previous !== registry) {
                const interrupted = previous !== null
                    && (!!pending || actionFailed || reviewing || !!bodyLoader.item?.hasDraft);
                observedActionTarget = {key: actionKey, registry: registry};
                // The first reading has no previous control to retire. Show it
                // immediately, including on an already watched Lovelace target.
                if (previous === null) syncRenderedContext();
                else {
                    if (interrupted && actionRow.available === true) {
                        actionFailed = true;
                        actionFeedback = qsTr("Device changed. Check the new target.");
                    }
                    targetInvalidated();
                }
            }
        }
        const revoked = actionRow.available === false && !actionRow.domain
            && (singleEntity ? displayFeed.online : actionFeed.online);
        if (definition.control && (actionRow.actions !== undefined || revoked)) {
            const withheld = !actionRow.actions?.length;
            if (actionsWithheld !== withheld) {
                actionsWithheld = withheld;
                if (withheld) targetInvalidated();
            }
        }
        if (saved && (actionRow.entity_id || actionRow.registry_id || actionRow.available === false)) {
            awaitingSession = null;
            if (actionRow.domain && saved.context === actionContext) restoreSessionState(saved);
        }
        if (!reviewing) return;
        const current = grantedEntityAction(shownAction);
        if (current && JSON.stringify(current) === JSON.stringify(shownAction)) return;
        resetInput();
        actionFailed = true;
        actionFeedback = qsTr("Action inputs changed. Open the action again to review them.");
    }
    function grantedEntityAction(action) {
        if (!action?.id) return null;
        return (actionRow.actions || []).find(candidate => candidate.id === action.id
            && Bindings.variant(candidate) === Bindings.variant(action)) || null;
    }
    function runEntityAction(action, values, configure) {
        if (!singleEntity || !canAct || renderedContext !== controlContext) return false;
        const grant = grantedEntityAction(action);
        if (!grant) return false;
        const fields = grant.fields || [];
        if (Object.keys(values || {}).some(key => !fields.some(field => field.name === key && !Bindings.secret(field)))) return false;
        run(grant, values, configure);
        return true;
    }
    function runLightAction(serviceId, values) {
        return automaticLight && runEntityAction(lightActions.find(candidate => candidate.id === serviceId), values, false);
    }
    ActionFeedback {
        id: confirmations
        row: tile.actionRow
        online: tile.activeOnBoard && (tile.singleEntity ? displayFeed.online : actionFeed.online)
    }
    function previewValue(action, field, reported) {
        return confirmations.value(action, field, reported);
    }
    function run(action, values, configure) {
        if (!canAct || renderedContext !== controlContext || !action || !action.id || !(actionRow.actions || []).some(current => current.id === action.id)) return;
        const defaults = revisedAction && action.id === revisedAction.id
            ? Bindings.actionDefaults(revisedAction, actionBinding, Templates.expression)
            : !singleEntity && Bindings.matchesAction(action, actionBinding) ? actionBinding.data || {} : {};
        const data = Bindings.actionData();
        for (const field of action.fields || []) {
            if (Bindings.secret(field)) continue;
            const live = Bindings.actionValue(values, field.name);
            const value = live === undefined ? Bindings.actionValue(defaults, field.name) : live;
            if (value !== undefined) data[field.name] = value;
        }
        requested = data; staged = Bindings.actionData(data); shownAction = action;
        // A live input can become invalid without a change to the saved defaults.
        // Keep it editable, including when the affected field is optional.
        const invalidInput = !valid && (action.fields || []).some(field => data[field.name] !== undefined
            && !savedTemplate(field, data[field.name]) && !Bindings.validActionValue(field, data[field.name], action.id));
        // Show both bounds when either is missing, so a later conflict can be
        // corrected on either side without reopening the saved action.
        showOptionalFields = configure === true || !!revisedAction || invalidInput || !!inputConflict
            || (action.id === "climate.set_temperature_range" && !valid);
        if (action.confirm || missingFields.length || revisedAction || invalidInput || inputConflict) {
            reviewing = true;
            return;
        }
        submit();
    }
    function submit() {
        const current = grantedEntityAction(shownAction);
        if (!canAct || !valid) return;
        if (!current || JSON.stringify(current) !== JSON.stringify(shownAction)) {
            resetInput(); actionFailed = true; actionFeedback = qsTr("The available controls changed. Choose the action again.");
            return;
        }
        const intent = automaticLight ? Bindings.requestedLightState(current.id, staged,
            (lightIntent?.state ?? displayRow.state) === "on") : null;
        const kind = automaticEntity || bodyPath === "controls/DeviceTile.qml" ? Presentation.typeFor(current, actionRow) : "";
        const fields = kind === "slider" || kind === "range" ? current.fields.map(field => field.name)
            : definition.filter === "slider" ? [primaryField.name]
            : current.id === "climate.set_temperature" ? ["temperature"] : [];
        const data = staged;
        const templates = Bindings.actionData(), literal = Bindings.actionData(data);
        for (const field of current.fields || []) {
            const key = field.name;
            if (savedTemplate(field, data[key])) {
                templates[key] = data[key];
                delete literal[key];
            }
        }
        if (Object.keys(templates).length) {
            pending = bridge.actWithTemplates(actionBinding.installationId, Bindings.wire(actionBinding), current.id, literal, templates);
            resetInput(); actionFailed = false; actionFeedback = qsTr("Sending…");
            return;
        }
        pending = bridge.act(actionBinding.installationId, Bindings.wire(actionBinding), current.id, staged);
        const tracking = confirmations.remember(pending, current, data, intent, fields);
        resetInput();
        actionFailed = false; actionFeedback = tracking ? "" : qsTr("Sending…");
    }
    Connections {
        target: tile.pending ? tile.bridge : null
        function onResult(requestId, ok, payload) {
            if (!tile.pending || requestId !== tile.pending) return;
            const tracked = confirmations.finish(requestId, ok);
            tile.pending = "";
            tile.actionFailed = !ok;
            tile.actionFeedback = ok && (tracked || tile.automaticLight) ? ""
                : payload.message || (ok ? qsTr("Action accepted.") : qsTr("Action failed."));
            tile.actionCompleted(ok);
        }
    }
    EntitySubscription { id: displayFeed; bridge: tile.bridge; binding: tile.sourceBinding; watching: tile.activeOnBoard }
    EntitySubscription { id: actionFeed; bridge: tile.bridge; binding: tile.actionBinding; watching: tile.activeOnBoard && !!tile.definition.control && !tile.singleEntity }
    readonly property string statusText: {
        const binding = sourceBinding;
        if (!binding.entityId) return automaticLight ? qsTr("Choose a light in widget properties.") : qsTr("Choose an entity in widget properties.");
        if (!binding.installationId) return qsTr("Choose an installation in widget properties.");
        if (!displayFeed.online && !displayRow.local) {
            const site = displayFeed.installation;
            const label = site.displayName || binding.installationName || qsTr("Installation");
            if (site.connected && !site.supported) return qsTr("%1 · Desktop sharing unavailable").arg(label);
            const stamp = Number(site.lastSeenMs || 0);
            return qsTr("%1 is offline").arg(label) + (stamp ? qsTr(" · Last seen %1").arg(Qt.formatDateTime(new Date(stamp), "yyyy-MM-dd hh:mm")) : "");
        }
        if (displayFeed.limitReached || actionFeed.limitReached) {
            const feed = displayFeed.limitReached ? displayFeed : actionFeed;
            return qsTr("Live subscriptions are full on %1. Updates resume when capacity is available.")
                    .arg(feed.installation.displayName || qsTr("this installation"));
        }
        if (!displayRow.entity_id) return displayRow.message || (displayRow.available === false ? qsTr("Entity unavailable or no longer shared.") : qsTr("Waiting for entity…"));
        if (hasReading) return "";
        // Some states are timestamps populated by the first action, image or event.
        if (!sourceBinding.attribute && definition.control && displayRow.available === true
                && ["action", "button", "input_button", "scene", "event", "image", "image_processing", "notify"].includes(displayRow.domain)) return "";
        if (displayRow.message) return displayRow.message;
        if (displayRow.state === "unknown") return qsTr("State unknown in Home Assistant.");
        if (displayRow.available === false || displayRow.state === "unavailable")
            return qsTr("Entity unavailable in Home Assistant.");
        if (binding.attribute) return qsTr("No value for the “%1” attribute.").arg(binding.attribute);
        return qsTr("Home Assistant has no state for this entity.");
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: height < 105 ? Theme.spaceXs : Theme.spaceS
        RowLayout {
            Layout.fillWidth: true
            visible: !tile.inCard && (!!nameLabel.text || !!homeLabel.text)
            spacing: Theme.spaceS
            PanelLabel {
                id: nameLabel
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: tile.entityName
                font.weight: Font.DemiBold
                color: Theme.ink
                elide: Text.ElideRight
                maximumLineCount: 1
            }
            PanelLabel {
                id: homeLabel
                Layout.maximumWidth: tile.width * 0.42
                text: tile.homeName
                color: Theme.muted
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
                maximumLineCount: 1
            }
        }
        PanelLabel {
            objectName: "desktopControlTarget"
            Layout.fillWidth: true
            text: tile.separateTarget ? qsTr("Controls %1").arg(tile.actionTargetName) : ""
            visible: !!text
            wrapMode: Text.Wrap
        }
        PanelLabel {
            Layout.fillWidth: true
            text: tile.statusText
            visible: !!text
            color: Theme.warning
        }
        QuietButton {
            visible: displayFeed.limitReached || actionFeed.limitReached
            text: qsTr("Retry subscription")
            onClicked: { if (displayFeed.limitReached) displayFeed.restart(); if (actionFeed.limitReached) actionFeed.restart(); }
        }
        Loader {
            objectName: "desktopEntityDetail"
            asynchronous: tile.inCard && !!tile.board?.isDashboard && tile.automaticEntity
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: !!tile.detailBody && !tile.reviewing && tile.renderedContext === tile.controlContext
            visible: active
            source: active ? Qt.resolvedUrl(tile.detailBody) : ""
            onLoaded: item.tile = tile
        }
        Loader {
            id: bodyLoader
            objectName: "desktopEntityBody"
            // A HA snapshot can resolve a whole column of automatic controls
            // together. Incubate them without blocking a moving dashboard.
            asynchronous: tile.inCard && !!tile.board?.isDashboard && tile.automaticEntity
            Layout.fillWidth: true
            Layout.fillHeight: !tile.compactBody || tile.glanceBody
            Layout.minimumHeight: 0
            Layout.alignment: Qt.AlignVCenter
            // Keep a named input's draft through review and rejection. Secret
            // fields must still be discarded when leaving the input form.
            active: !!tile.bodyPath && (!tile.reviewing || (tile.bodyPath === "controls/InputTile.qml" && !Bindings.secret(tile.primaryField)))
                && tile.renderedContext === tile.controlContext
            visible: active && !tile.reviewing && !!tile.sourceBinding.entityId
            source: active ? Qt.resolvedUrl(tile.bodyPath) : ""
            onLoaded: item.tile = tile
        }
        QuietButton {
            visible: !tile.sourceBinding.entityId && !!tile.widgetIdKey && typeof tile.board?.openInspector === "function"
            text: qsTr("Configure widget")
            onClicked: tile.board.openInspector("widget", tile.widgetIdKey)
        }
        Item { Layout.fillHeight: true; visible: !tile.sourceBinding.entityId }
        ScrollView {
            visible: tile.reviewing
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: parent.width
                PanelLabel {
                    Layout.fillWidth: true
                    visible: !tile.separateTarget
                    text: tile.actionTargetName
                }
                ActionFields {
                    objectName: "desktopActionReviewFields"
                    Layout.fillWidth: true
                    live: true
                    fields: tile.missingFields
                    values: tile.staged
                    onChanged: (name, value) => {
                        if (!tile.reviewing) return;
                        const data = Bindings.actionData(tile.staged);
                        if (value === undefined) delete data[name]; else data[name] = value;
                        tile.staged = data;
                    }
                }
                RowLayout {
                    ActionButton { text: tile.shownAction.label || qsTr("Confirm"); primary: true; enabled: tile.canAct && tile.valid; onClicked: tile.submit() }
                    QuietButton { text: qsTr("Cancel"); onClicked: tile.resetInput() }
                }
            }
        }
        PanelLabel {
            objectName: "desktopEntityActionStatus"
            Layout.fillWidth: true
            text: tile.actionStatus || tile.feedback || (tile.pending ? qsTr("Sending…") : "")
            Accessible.name: text
            // One unavailable entity may be both the display and the control.
            visible: !!text && (tile.separateTarget || text !== tile.statusText)
            color: tile.failed || tile.actionBinding.reviewRequired ? Theme.warning : Theme.secondary
        }
    }
}
