pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"
import "../widgets/homeassistant/Bindings.js" as Bindings
import "LeafCards.js" as Cards
import "Community.js" as Community

Rectangle {
    id: leaf
    objectName: "lovelaceLeaf-" + entity
    required property var card
    required property var board
    required property string installationId
    required property bool live
    property bool prepareHistory: false
    property bool reviewRequired: false
    signal navigate(string path)

    readonly property string kind: Cards.kind(card)
    readonly property bool compact: card._whatCompact === true
    readonly property bool heading: kind === "heading"
    readonly property bool button: kind === "button"
    readonly property bool vertical: button ? !buttonStyle?.horizontal : card.vertical === true
    readonly property bool trailingState: !!buttonStyle?.trailing && !!title && !!stateText && width >= 145
    readonly property bool interactive: enabled && live && !!board && !board.editing && kind !== "unsupported"
        && !Community.protectedButton(card)
    readonly property string entity: kind === "unsupported" ? "" : Cards.entity(card)
    readonly property string mode: Cards.body(card, entity)
    readonly property string inlineEntity: mode === "details/CameraTile.qml" ? Cards.pictureEntity(card, entity) : entity
    readonly property bool inlineState: !!mode && inlineEntity === entity
    readonly property string domain: entity.split(".")[0]
    readonly property string attribute: Cards.text(card.attribute)
    readonly property EntityWidget inlineWidget: content.status === Loader.Ready ? (content.item as EntityWidget) : null
    readonly property EntityWidget detailWidget: details.status === Loader.Ready ? (details.item as EntityWidget) : null
    // Keep only the editor shell when scrolled away. EntityWidget stops both
    // subscriptions, drops its live controls and clears any secret review fields.
    readonly property bool retainInline: content.sending || !!inlineWidget?.sessionState
    readonly property bool retainOffscreen: !!detailTarget || retainInline || !!message
    readonly property bool reusable: !retainOffscreen && !face.activeFocus && !tap.pressed
        && !singleTap.running && !confirmation
    // Plain state-filter rows use the page's existing watch. Only visible
    // rows read full data, and detail panes still own independent watches.
    property LovelaceFilter statePage: null
    readonly property var pageFeed: statePage && live && statePage.installationId === installationId
        ? statePage.feedsById.get(entity) ?? null : null
    property var pageRow: ({})
    function refreshPageRow() {
        pageRow = pageFeed && statePage?.owner ? statePage.owner.state(installationId, pageFeed.binding) : {};
    }
    onPageFeedChanged: refreshPageRow()
    Connections {
        target: leaf.pageFeed?.updates ?? null
        function onChanged() { leaf.refreshPageRow(); }
    }
    readonly property var row: inlineState ? inlineWidget?.displayRow || ({}) : statePage ? pageRow : feed.row
    // A name-only YAML row can resolve to another registry entry between
    // gestures. Missing offscreen data must not close the same row's details.
    property string observedRegistry: ""
    property bool hadActions: false
    onRowChanged: {
        const allowed = !!row.actions?.length;
        const interrupted = hadActions && !allowed &&
            (tap.pressed || singleTap.running || confirmation?.request?.entity === entity);
        hadActions = allowed;
        if (row.entity_id && observedRegistry !== (row.registry_id || "")) {
            observedRegistry = row.registry_id || "";
            clearInteraction();
        } else if (interrupted) {
            // A press or delayed action cannot span withdrawal and regrant.
            clearInteraction();
        }
    }
    // Keep the ordinary entity fallback for older servers, unapproved imports
    // and any template rejected by the integration. Only watch visible cards.
    Repeater {
        id: labels
        model: leaf.card._whatTemplates?.length && leaf.live && !leaf.reviewRequired && !leaf.board?.editing
            ? Community.captionFields(leaf.card) : null
        delegate: EntitySubscription {
            required property var modelData
            bridge: feed.bridge
            binding: ({installationId: leaf.installationId, template: modelData.source})
            watching: leaf.live && !leaf.reviewRequired && !leaf.board?.editing
        }
    }
    readonly property var captionValues: {
        const values = {};
        for (let n = 0; n < labels.count; ++n) {
            const watcher = labels.itemAt(n);
            if (!watcher?.configured || !watcher.online || watcher.row?.available !== true) continue;
            const name = watcher.modelData.name;
            if (["primary","secondary","icon"].includes(name))
                values[name] = String(watcher.row.state ?? "").trim().slice(0,1024);
        }
        return values;
    }
    readonly property var buttonStyle: card._whatButton === true ? Community.buttonFace(card, row, Theme) : null
    readonly property var readingIds: card._whatButton === true && card.custom_fields
        && typeof card.custom_fields === "object" && !(card.custom_fields instanceof Array)
        && typeof backendManager !== "undefined"
        ? backendManager.lovelaceButtonReadings(card.custom_fields) : []
    readonly property string title: captionValues.primary || (buttonStyle?.title && card.show_name !== false ? buttonStyle.title
        : Cards.title(card, row, entity))
    readonly property string stateText: {
        if (captionValues.secondary || card._whatSecondary) return captionValues.secondary || card._whatSecondary
        if (captionValues.primary) return ""
        if (!entity || card.hide_state || card.show_state === false || (button && !card.show_state)) return ""
        if (inlineState && !card.state_content && !attribute) return ""
        if (!live) return "—"
        if (!inlineState && !feed.online && !row.local) return qsTr("Offline")
        if (feed.limitReached) return qsTr("Waiting for subscription")
        if (row.available === false) return row.message || qsTr("Unavailable")
        if (!row.entity_id) return qsTr("Waiting…")
        return (buttonStyle && Community.buttonDisplay(card, row)) || Cards.state(card, row)
    }
    readonly property color accent: buttonStyle?.ink || Cards.ink(card, row, Theme.accent)
    readonly property bool inactive: row.available === false || row.state === "off" || row.state === "unavailable"
    readonly property string iconName: {
        if (card.show_icon === false) return ""
        if (captionValues.icon && /^mdi:[a-z0-9-]+$/.test(captionValues.icon)) return captionValues.icon
        if (buttonStyle?.icon) return buttonStyle.icon
        if (typeof card.icon === "string" && card.icon.startsWith("mdi:")) return card.icon
        if (kind === "unsupported") return "mdi:puzzle-outline"
        if (entity) return Bindings.entityIcon({domain: domain, icon: row.icon})
        return button ? "mdi:gesture-tap" : ""
    }
    readonly property string warning: {
        if (kind === "unsupported") return qsTr("Unsupported card · %1").arg(Cards.text(card.type) || qsTr("Missing type"))
        if (["picture", "picture-entity", "picture-glance"].includes(card.type) && !mode)
            return qsTr("Choose a camera or image entity. External pictures are disabled.")
        if (kind === "entity" && !entity) return qsTr("This card needs an entity.")
        if (card.type === "statistics-graph") return qsTr("Showing recorded readings for the last hour.")
        return ""
    }
    readonly property int inset: heading || compact || buttonStyle?.horizontal || buttonStyle?.minHeight ? Theme.spaceS : Theme.spaceM
    implicitWidth: 260
    implicitHeight: kind === "divider" ? 1 : Math.max(buttonStyle?.minHeight || 0, column.implicitHeight + 2 * inset)
    radius: kind === "divider" ? 0 : buttonStyle?.radius || Theme.cornerRadius * 1.5
    color: kind === "divider" ? Theme.separator : hover.hovered ? Theme.hover
        : heading || card._whatHeadingBadge ? "transparent" : buttonStyle?.background || Theme.surface
    border.width: face.activeFocus ? Theme.focusStroke : 1
    border.color: face.activeFocus ? Theme.focusRing : heading || compact || kind === "divider" ? "transparent" : buttonStyle?.border || Theme.cardEdge
    clip: true

    // Only share the inline subscription when it actually supplies the caption.
    EntitySubscription {
        id: feed
        bridge: typeof backendManager !== "undefined" ? backendManager.homeAssistant : null
        binding: leaf.statePage ? {installationId: leaf.installationId}
                 : {installationId: leaf.installationId, entityId: leaf.entity,
                    attribute: leaf.attribute || ((leaf.card.state_content && leaf.card.state_content !== "state") || leaf.card.state_display ? "state" : "")}
        watching: !leaf.statePage && leaf.live && !!leaf.entity && !leaf.inlineState
    }

    property string detailTarget: ""
    property bool dispatchOnly: false
    readonly property bool detailsVisible: !!detailTarget && (!dispatchOnly || !!detailWidget?.reviewing || !!detailWidget?.actionFailed)
    property var confirmation: null
    property string message: ""
    Timer {
        id: singleTap
        property point origin
        property bool icon
        interval: Qt.styleHints.mouseDoubleClickInterval
        onTriggered: leaf.dispatchGesture("tap_action", icon)
    }
    function clearInteraction() {
        if (tap.pressed) tap.targetChangedDuringPress = true
        singleTap.stop()
        confirmation = null
        detailTarget = ""
        dispatchOnly = false
        message = ""
    }
    onCardChanged: clearInteraction()
    onInstallationIdChanged: clearInteraction()
    onInteractiveChanged: {
        singleTap.stop()
        if (confirmation) clearInteraction()
    }
    onReviewRequiredChanged: clearInteraction()

    function iconHit(point) {
        const pos = point && circle.visible ? circle.mapFromItem(hitArea, point.x, point.y) : null
        return !!pos && circle.contains(pos)
    }
    function gestureConfig(name, icon) {
        // A tile's icon is an independent control. A missing icon action must
        // never inherit a service call or navigation assigned to the card.
        const specific = icon ? card["icon_" + name] : undefined
        return icon && (card.type === "tile" || specific !== undefined) ? specific : card[name]
    }
    function gesture(name, point) {
        dispatchGesture(name, iconHit(point))
    }
    function dispatchGesture(name, icon) {
        if (!interactive || detailWidget?.pending || detailWidget?.reviewing || inlineWidget?.reviewing || inlineWidget?.pending) return
        let config = gestureConfig(name, icon)
        if (config === undefined) {
            if (name !== "tap_action" && icon && card.type === "tile") return
            const toggle = name === "tap_action" && domain !== "script" && (button || (icon && card.type === "tile"))
                && (row.actions || []).some(item => item.id === Cards.toggleService(entity))
            config = {action: toggle ? "toggle" : entity ? "more-info" : "none"}
        }
        if (config?.action === "none") return
        if (dispatchOnly) clearInteraction()
        message = ""
        confirmation = null
        const request = Cards.command(config, entity, row)
        if (request && reviewRequired) {
            message = qsTr("Review this dashboard before using controls.")
            return
        }
        // A card-level confirmation also covers implicit gestures. Never
        // weaken it when the gesture omits or explicitly clears confirmation.
        if (card._whatButton && card.confirmation && !config?.confirmation)
            config = Object.assign({}, config, {confirmation: card.confirmation})
        if (config?.confirmation || (request && request.entity !== entity)) {
            if (request && request.entity !== entity) {
                dispatchOnly = true
                detailTarget = request.entity
            }
            confirmation = {config, request}
            return
        }
        perform(config, request)
    }

    function confirmGesture() {
        const pending = confirmation
        confirmation = null
        if (pending) perform(pending.config, pending.request)
    }

    function perform(config, request) {
        if (!interactive) return
        if (config?.action === "navigate") {
            const path = Cards.text(config.navigation_path)
            if (board?.isDashboard === false) message = qsTr("View links work inside a dashboard profile.")
            else if (path && !/^(?:[a-z]+:|\/\/)/i.test(path)) navigate(path)
            else message = qsTr("Choose a view in this dashboard.")
            return
        }
        if (config?.action === "more-info") {
            const target = Cards.entityId(config.entity ?? entity)
            dispatchOnly = false
            if (!target) message = qsTr("Choose an entity to see details.")
            else detailTarget = detailTarget === target ? "" : target
            return
        }
        if (!request) {
            message = qsTr("This action requires a supported service and one entity target.")
            return
        }
        if (reviewRequired) return
        // Never enqueue a command for a future reconnect. A new target may need
        // to open first. In that case require another explicit user gesture.
        const inlineTarget = mode === "auto" && entity === request.entity
        if (!inlineTarget) {
            dispatchOnly = true
            detailTarget = request.entity
        }
        const tile = inlineTarget ? inlineWidget : detailWidget
        // A different target's available fields are known only after its details load.
        if (request.entity !== entity) request = Cards.command(config, entity, tile?.actionRow)
        const grant = Cards.grantFor(tile?.actionRow || {}, request)
        if (!tile || tile.actionBinding.installationId !== installationId || !grant ||
                !tile.runEntityAction(grant, request.data, false)) {
            message = tile?.actionRow?.entity_id ? qsTr("This action or its values aren't allowed for this entity.")
                                                : qsTr("Wait for the entity to connect, then try again.")
            if (!inlineTarget) dispatchOnly = false
        } else if (!inlineTarget && !tile.reviewing && !tile.pending) {
            detailTarget = ""
        }
    }

    // Grid cards can be stretched to a square. Use the extra space for the
    // primary gesture, without intercepting sliders or confirmation buttons.
    Item {
        id: hitArea
        width: leaf.width
        height: leaf.mode || leaf.confirmation || leaf.detailsVisible
                ? Math.min(leaf.height, column.y + face.height + Theme.spaceXs) : leaf.height
    }

    ColumnLayout {
        id: column
        x: leaf.inset
        width: Math.max(0, leaf.width - 2 * leaf.inset)
        y: Math.max(leaf.inset, (leaf.height - implicitHeight) / 2)
        spacing: Theme.spaceS

        ColumnLayout {
            id: face
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: Theme.spaceS
            visible: leaf.kind !== "divider"
            readonly property bool actionable: leaf.interactive && (!!leaf.entity || !!leaf.card.tap_action
                || !!leaf.card.icon_tap_action || !!leaf.card.hold_action || !!leaf.card.double_tap_action
                || !!leaf.card.icon_hold_action || !!leaf.card.icon_double_tap_action)
            activeFocusOnTab: actionable
            Accessible.role: actionable ? Accessible.Button : Accessible.StaticText
            Accessible.name: [leaf.title || leaf.row.name || leaf.entity, leaf.stateText].filter(Boolean).join(" · ") || qsTr("Card action")
            Accessible.onPressAction: leaf.gesture("tap_action")
            Keys.onReturnPressed: event => { if (!event.isAutoRepeat) leaf.gesture("tap_action") }
            Keys.onSpacePressed: event => { if (!event.isAutoRepeat) leaf.gesture("tap_action") }
            HoverHandler { id: hover; parent: hitArea; enabled: face.actionable; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                id: tap
                property bool targetChangedDuringPress: false
                onPressedChanged: if (pressed) targetChangedDuringPress = false
                parent: hitArea
                enabled: face.actionable
                longPressThreshold: 0.5
                onTapped: eventPoint => {
                    if (targetChangedDuringPress) return
                    const pos = eventPoint.position
                    const icon = leaf.iconHit(pos)
                    if (!leaf.gestureConfig("double_tap_action", icon)) {
                        singleTap.stop()
                        leaf.dispatchGesture("tap_action", icon)
                    } else if (singleTap.running && singleTap.icon === icon
                               && Math.hypot(pos.x - singleTap.origin.x, pos.y - singleTap.origin.y)
                               <= Qt.styleHints.startDragDistance) {
                        singleTap.stop()
                        leaf.dispatchGesture("double_tap_action", icon)
                    } else {
                        singleTap.origin = pos
                        singleTap.icon = icon
                        singleTap.restart()
                    }
                }
                onLongPressed: {
                    if (targetChangedDuringPress) return
                    singleTap.stop()
                    leaf.gesture("hold_action", point.position)
                }
            }

            GridLayout {
                visible: !!leaf.iconName || !!leaf.title || !!leaf.stateText
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                columns: leaf.vertical ? 1 : 2
                rowSpacing: Theme.spaceXs
                columnSpacing: Theme.spaceS
                Rectangle {
                    id: circle
                    objectName: "lovelaceIcon"
                    visible: !!leaf.iconName
                    Layout.alignment: Qt.AlignCenter
                    readonly property int side: leaf.buttonStyle?.iconBox || (leaf.vertical
                        ? Math.min(90, Math.max(30, parseInt(leaf.card.icon_height) || 42))
                        : leaf.compact || leaf.heading || leaf.mode || leaf.button ? 28 : 40)
                    implicitWidth: side
                    implicitHeight: side
                    radius: width / 2
                    color: leaf.buttonStyle?.iconFill || (leaf.heading || leaf.vertical || leaf.button ? "transparent" : Theme.wash(glyph.ink))
                    Glyph {
                        id: glyph
                        anchors.centerIn: parent
                        width: leaf.buttonStyle?.iconSize || (leaf.vertical ? circle.side : Math.round(circle.side * 0.61))
                        height: width
                        name: leaf.iconName || "mdi:shape-outline"
                        ink: leaf.inactive && !leaf.buttonStyle?.ink ? Theme.muted : leaf.accent
                    }
                }
                GridLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    flow: GridLayout.TopToBottom
                    rows: leaf.trailingState ? 2 : 3
                    rowSpacing: 1
                    columnSpacing: Theme.spaceXs
                    PanelLabel {
                        id: nameLabel
                        objectName: "lovelaceName"
                        Layout.rowSpan: leaf.trailingState && !leaf.buttonStyle?.label ? 2 : 1
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        visible: !!text
                        text: leaf.title
                        color: leaf.buttonStyle?.nameInk || Theme.ink
                        font.pixelSize: leaf.buttonStyle?.nameSize || (leaf.heading && leaf.card.heading_style !== "subtitle" ? Theme.fontHeading : Theme.fontBody)
                        font.weight: Font.DemiBold
                        maximumLineCount: leaf.compact && !leaf.card._whatHeadingBadge ? 2 : 1
                        horizontalAlignment: leaf.vertical ? Text.AlignHCenter : Text.AlignLeft
                        elide: Text.ElideRight
                    }
                    PanelLabel {
                        visible: !!text
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: leaf.buttonStyle?.label || ""
                        font.pixelSize: Theme.fontCaption
                        color: Theme.secondary
                        horizontalAlignment: leaf.vertical ? Text.AlignHCenter : Text.AlignLeft
                        elide: Text.ElideRight
                    }
                    PanelLabel {
                        id: stateLabel
                        objectName: "lovelaceState"
                        Layout.fillWidth: !leaf.trailingState
                        Layout.maximumWidth: leaf.trailingState ? Math.max(44, leaf.width * 0.39) : Infinity
                        Layout.rowSpan: leaf.trailingState ? 2 : 1
                        Layout.minimumWidth: 0
                        visible: !!text
                        text: leaf.stateText
                        readonly property bool featured: !leaf.compact && ["sensor","entity"].includes(leaf.card.type)
                        font.pixelSize: leaf.buttonStyle?.stateSize || (featured ? Theme.fontReading : Theme.fontBody)
                        font.weight: featured ? Font.DemiBold : Font.Normal
                        font.features: ({"tnum": 1})
                        color: leaf.row.available === false ? Theme.warning : leaf.buttonStyle?.valueInk || (featured ? Theme.ink : Theme.secondary)
                        maximumLineCount: leaf.trailingState ? 1 : 2
                        horizontalAlignment: leaf.trailingState ? Text.AlignRight : leaf.vertical ? Text.AlignHCenter : Text.AlignLeft
                        elide: Text.ElideRight
                    }
                }
            }
            PanelLabel {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                visible: leaf.kind === "markdown"
                // Plain text prevents HTML, network images and file URLs in imported content.
                text: visible ? Cards.text(leaf.card.content) : ""
                font.pixelSize: Theme.fontBody
                color: Theme.ink
            }
        }

        Loader {
            id: readings
            active: leaf.readingIds.length > 0
            visible: active
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            sourceComponent: Grid {
                columns: width >= 380 ? 2 : 1
                spacing: Theme.spaceXs
                Repeater {
                    model: leaf.readingIds
                    delegate: Item {
                        id: metric
                        required property string modelData
                        objectName: "communityReading-" + modelData
                        width: Math.max(0, (readings.width - (parent.columns-1)*parent.spacing) / parent.columns)
                        height: 40
                        readonly property var sample: watch.row
                        readonly property bool valid: watch.online && !!sample.entity_id && sample.available !== false
                        readonly property string value: valid ? Cards.state({},sample) : "—"
                        readonly property bool percent: valid && sample.unit === "%" && Number.isFinite(+sample.state)
                        EntitySubscription {
                            id: watch
                            bridge: feed.bridge
                            binding: ({installationId:leaf.installationId, entityId:metric.modelData})
                            watching: leaf.live && !leaf.reviewRequired && !leaf.board?.editing
                        }
                        Text {
                            anchors.left: parent.left
                            anchors.right: measure.left
                            anchors.rightMargin: Theme.spaceXs
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: metric.sample.name || metric.modelData.split(".")[1].replace(/_/g," ")
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontCaption
                            color: leaf.buttonStyle?.nameInk || Theme.muted
                        }
                        Text {
                            id: measure
                            anchors.right: parent.right
                            width: Math.min(implicitWidth, parent.width * 0.46)
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: metric.value
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            font.weight: Font.DemiBold
                            color: leaf.buttonStyle?.valueInk || Theme.ink
                        }
                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 5
                            width: parent.width
                            height: metric.percent ? 4 : 1
                            color: Theme.separator
                            radius: 2
                            Rectangle {
                                visible: metric.percent
                                height: parent.height
                                radius: parent.radius
                                width: visible ? parent.width * Math.max(0, Math.min(1,+metric.sample.state / 100)) : 0
                                color: leaf.accent
                            }
                        }
                    }
                }
            }
        }
        PanelLabel {
            Layout.fillWidth: true
            visible: !!text
            text: leaf.warning
            color: Theme.warning
        }
        Loader {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            active: leaf.live && leaf.card._whatDisplays === true && leaf.row.available === true
                    && !!leaf.row.display_layout?.length
            visible: active
            sourceComponent: DisplayPreview { screens: leaf.row.display_layout || [] }
        }
        Loader {
            id: content
            property bool sending: false
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: leaf.inlineWidget?.reviewing ? 208 : Cards.bodyHeight(leaf.mode, leaf.domain)
            visible: !!leaf.mode
            active: !!leaf.mode && (leaf.live || leaf.retainInline || leaf.prepareHistory)
            asynchronous: leaf.mode === "details/HistoryTile.qml" && !leaf.live
            clip: true
            sourceComponent: EntityWidget {
                board: leaf.board
                activeOnBoard: leaf.live
                // Keep the shell through the result handler, which clears pending
                // before publishing feedback or discarding a submitted draft.
                onPendingChanged: if (pending) content.sending = true
                onActionCompleted: content.sending = false
                onActionContextChanged: content.sending = false
                inCard: true
                definition: leaf.mode === "auto" ? {kind: "HaEntity", control: true}
                                                   : {body: leaf.mode, control: false}
                widgetSettings: ({
                    display: {installationId: leaf.installationId, entityId: leaf.inlineEntity,
                              reviewRequired: leaf.reviewRequired, attribute: leaf.inlineState ? leaf.attribute : ""},
                    gaugeMin: Number.isFinite(leaf.card.min) ? leaf.card.min : 0,
                    gaugeMax: Number.isFinite(leaf.card.max) ? leaf.card.max : 100,
                    cameraFps: leaf.inlineEntity.startsWith("camera.")
                        ? (leaf.card.camera_view === "live" ? 24 : 1) : undefined,
                    decimals: leaf.card.precision ?? leaf.card.decimals, iconColor: String(leaf.accent)
                })
            }
        }
        Loader {
            Layout.fillWidth: true
            active: !!leaf.confirmation
            visible: active
            sourceComponent: ColumnLayout {
                PanelLabel {
                    Layout.fillWidth: true
                    text: Cards.text(leaf.confirmation?.config.confirmation?.text) || qsTr("Confirm action?")
                    color: Theme.ink
                }
                PanelLabel {
                    Layout.fillWidth: true
                    visible: !!text
                    text: leaf.confirmation?.request ? leaf.confirmation.request.service + " · " + leaf.confirmation.request.entity : ""
                }
                RowLayout {
                    ActionButton {
                        compact: true
                        primary: true
                        text: qsTr("Confirm")
                        objectName: "lovelaceConfirmGesture"
                        onClicked: leaf.confirmGesture()
                    }
                    QuietButton { compact: true; text: qsTr("Cancel"); onClicked: leaf.clearInteraction() }
                }
            }
        }
        PanelLabel {
            Layout.fillWidth: true
            visible: !!text
            text: leaf.message
            color: Theme.warning
        }
        Rectangle {
            visible: leaf.detailsVisible
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.separator
        }
        Loader {
            id: details
            visible: leaf.detailsVisible
            active: !!leaf.detailTarget
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: leaf.detailWidget?.reviewing ? 224 : 38 + Cards.bodyHeight("auto", leaf.detailTarget.split(".")[0])
            clip: true
            sourceComponent: EntityWidget {
                board: leaf.board
                activeOnBoard: leaf.live
                // Leave the live preview in place while opening its state and controls.
                showCameraPreview: leaf.detailsVisible && !(leaf.detailTarget === leaf.inlineEntity
                    && (leaf.mode === "details/CameraTile.qml" || leaf.mode === "auto"))
                definition: ({kind: "HaEntity", control: true})
                widgetSettings: ({display: {installationId: leaf.installationId, entityId: leaf.detailTarget,
                                            entityName: leaf.detailTarget, reviewRequired: leaf.reviewRequired}})
                onActionCompleted: ok => {
                    if (ok && leaf.dispatchOnly && !reviewing) leaf.clearInteraction()
                }
                onReviewingChanged: if (reviewing) leaf.dispatchOnly = false
                onTargetInvalidated: if (leaf.confirmation) leaf.clearInteraction()
            }
        }
        Loader {
            active: leaf.detailsVisible
            visible: active
            sourceComponent: QuietButton {
                compact: true
                enabled: !leaf.detailWidget?.pending
                text: qsTr("Close details")
                onClicked: leaf.clearInteraction()
            }
        }
    }
}

