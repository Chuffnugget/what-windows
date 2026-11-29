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
    readonly property string entityName: displayRow.name || sourceBinding.entityName || ""
    readonly property string homeName: displayFeed.installation.name || sourceBinding.installationName || ""
    readonly property bool editsDisplayedState: !!sourceBinding.entityId && !sourceBinding.attribute
        && sourceBinding.entityId === actionBinding.entityId && sourceBinding.installationId === actionBinding.installationId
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
    readonly property var actionRow: singleEntity ? displayRow : actionFeed.row
    readonly property bool separateTarget: !!definition.control && !!displayBinding.entityId && !!actionBinding.entityId
        && (displayBinding.installationId !== actionBinding.installationId
            || (displayBinding.registryId && actionBinding.registryId
                ? displayBinding.registryId !== actionBinding.registryId : displayBinding.entityId !== actionBinding.entityId))
    readonly property string actionTargetName: [actionFeed.installation.name || actionBinding.installationName || actionBinding.installationId,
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
        case "image": case "camera": return "details/CameraTile.qml";
        case "calendar": return "details/CalendarTile.qml";
        case "group": return "details/GroupTile.qml";
        case "weather": return "details/ForecastTile.qml";
        case "todo": return "details/TodoTile.qml";
        default: return "";
        }
    }
    readonly property string bodyPath: {
        if (automaticLight) return "controls/LightTile.qml";
        if (definition.kind === "HaLight") return "controls/DeviceTile.qml";
        if (!automaticEntity) return definition.body || "";
        if (!displayRow.entity_id) return "";
        if (entityCapabilities.length) return "controls/EntityControls.qml";
        return detailBody ? "" : "readings/EntityStateTile.qml";
    }
    readonly property var lightActions: automaticLight && actionRow.domain === "light"
        ? (actionRow.actions || []).filter(action => ["light.turn_on", "light.turn_off", "light.toggle", "light.set_effect"].includes(action.id)) : []
    readonly property var value: Bindings.attributeValue(displayRow, sourceBinding)
    readonly property string valueText: {
        const digits = widgetSettings.decimals;
        const numeric = value !== null && value !== undefined && String(value).trim() && Number.isFinite(Number(value));
        const reading = numeric && Number.isInteger(digits) && digits >= 0 && digits <= 6
            ? Number(value).toLocaleString(Qt.locale(), "f", digits) : Bindings.readable(value);
        return reading + (displayRow.unit && !sourceBinding.attribute ? " " + displayRow.unit : "");
    }
    readonly property bool hasReading: displayFeed.online && displayRow.available !== false
        && value !== undefined && value !== null && typeof value !== "object"
        && !["", "unknown", "unavailable", "NaN"].includes(String(value).trim())
    readonly property string actionStatus: {
        if (!definition.control) return "";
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
        return "";
    }
    readonly property bool canAct: activeOnBoard && board && !board.editing && (singleEntity ? displayFeed.online : actionFeed.online)
        && !!actionBinding.installationId && !actionBinding.reviewRequired
        && (singleEntity ? actionRow.available === true && !!actionRow.actions?.length && (!automaticLight || hasReading) : !!descriptor.id) && !pending
        && actionRow.available !== false
    readonly property var descriptor: (actionRow.actions || []).find(action => Bindings.matchesAction(action, actionBinding)) || ({})
    readonly property var primaryField: (descriptor.fields || []).find(field => field.name === actionBinding.field) || Bindings.actionField(definition.filter, descriptor) || ({})
    readonly property string actionContext: JSON.stringify([Bindings.key(actionBinding), actionBinding.service || "", actionBinding.variant || "", actionBinding.field || "", actionBinding.reviewRequired || false])
    property string renderedContext: ""
    property string pending: ""
    readonly property var lightIntent: confirmations.light
    property string actionFeedback: ""
    property bool actionFailed: false
    readonly property bool failed: actionFailed || confirmations.overdue
    readonly property string feedback: !actionFailed && confirmations.overdue
        ? (automaticLight ? qsTr("Light hasn’t confirmed the change. Showing its reported state.")
                          : qsTr("Home Assistant hasn’t confirmed the change. Showing its reported value.")) : actionFeedback
    property var staged: ({})
    property var requested: ({})
    property bool showOptionalFields: false
    property bool reviewing: false
    property var shownAction: ({})
    readonly property var missingFields: (shownAction.fields || []).filter(field => showOptionalFields || Bindings.secret(field) || (field.required && requested[field.name] === undefined))
    readonly property bool valid: (shownAction.fields || []).every(field => {
        if (!field.required) return true;
        const value = staged[field.name];
        if (value === undefined || value === null) return false;
        if (value !== "") return true;
        return field.name === "value" && !Bindings.secret(field) && Number(field.min_length || 0) === 0
                && ["text.set_value", "input_text.set_value"].includes(shownAction.id);
    })
    function resetInput() {
        reviewing = false;
        showOptionalFields = false;
        staged = {}; requested = {}; shownAction = {};
    }
    function syncRenderedContext() { renderedContext = actionContext; }
    onActionContextChanged: {
        resetInput(); confirmations.clear(); pending = ""; actionFeedback = ""; actionFailed = false;
        if (automaticEntity) Qt.callLater(syncRenderedContext);
    }
    Component.onCompleted: syncRenderedContext()
    onCanActChanged: if (!canAct) resetInput()
    function grantedEntityAction(action) {
        if (!action?.id) return null;
        return (actionRow.actions || []).find(candidate => candidate.id === action.id
            && Bindings.variant(candidate) === Bindings.variant(action)) || null;
    }
    function runEntityAction(action, values, configure) {
        if (!singleEntity || !canAct || (automaticEntity && renderedContext !== actionContext)) return false;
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
        if (!canAct || !action || !action.id || !(actionRow.actions || []).some(current => current.id === action.id)) return;
        const defaults = !singleEntity && Bindings.matchesAction(action, actionBinding) ? actionBinding.data || {} : {};
        const data = {};
        for (const field of action.fields || []) {
            if (!Bindings.secret(field) && defaults[field.name] !== undefined) data[field.name] = defaults[field.name];
            if (!Bindings.secret(field) && values && values[field.name] !== undefined) data[field.name] = values[field.name];
        }
        showOptionalFields = configure === true;
        requested = data; staged = Object.assign({}, data); shownAction = action;
        if (action.confirm || missingFields.length) {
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
        const templates = {}, literal = Object.assign({}, data);
        for (const field of current.fields || []) {
            const key = field.name;
            if (!Bindings.secret(field) && Templates.expression(data[key]) && actionBinding.data?.[key] === data[key]) {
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
        target: tile.bridge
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
        if (!displayFeed.online) {
            const site = displayFeed.installation;
            const label = site.name || binding.installationName || qsTr("Installation");
            if (site.connected && !site.supported) return qsTr("%1 · Desktop sharing unavailable").arg(label);
            const stamp = Number(site.lastSeenMs || 0);
            return qsTr("%1 is offline").arg(label) + (stamp ? qsTr(" · Last seen %1").arg(Qt.formatDateTime(new Date(stamp), "yyyy-MM-dd hh:mm")) : "");
        }
        if (displayFeed.limitReached || actionFeed.limitReached) {
            const feed = displayFeed.limitReached ? displayFeed : actionFeed;
            return qsTr("Live subscriptions are full on %1. Updates resume when capacity is available.")
                    .arg(feed.installation.name || qsTr("this installation"));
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
        spacing: Theme.spaceS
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
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: !!tile.detailBody && !tile.reviewing && tile.renderedContext === tile.actionContext
            visible: active
            source: active ? Qt.resolvedUrl(tile.detailBody) : ""
            onLoaded: item.tile = tile
        }
        Loader {
            objectName: "desktopEntityBody"
            Layout.fillWidth: true
            Layout.fillHeight: !tile.compactBody
            Layout.alignment: Qt.AlignTop
            active: !!tile.bodyPath && !tile.reviewing && (!tile.automaticEntity || tile.renderedContext === tile.actionContext)
            visible: active && !!tile.sourceBinding.entityId
            source: active ? Qt.resolvedUrl(tile.bodyPath) : ""
            onLoaded: item.tile = tile
        }
        QuietButton {
            visible: !tile.sourceBinding.entityId && !!tile.widgetIdKey && typeof tile.board?.openInspector === "function"
            text: qsTr("Configure widget")
            onClicked: tile.board.openInspector("widget", tile.widgetIdKey)
        }
        Item { Layout.fillHeight: true; visible: !tile.sourceBinding.entityId || (tile.compactBody && !tile.reviewing) }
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
                    Layout.fillWidth: true
                    live: true
                    fields: tile.missingFields
                    values: tile.staged
                    onChanged: (name, value) => { if (!tile.reviewing) return; const data = Object.assign({}, tile.staged); data[name] = value; tile.staged = data; }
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
            text: tile.actionStatus || tile.feedback
            visible: !!text
            color: tile.failed || tile.actionBinding.reviewRequired ? Theme.warning : Theme.secondary
        }
    }
}
