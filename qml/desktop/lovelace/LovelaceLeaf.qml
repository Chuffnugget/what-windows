pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"
import "../widgets/homeassistant/Bindings.js" as Bindings
import "LeafCards.js" as Cards

Rectangle {
    id: leaf
    objectName: "lovelaceLeaf-" + entity
    required property var card
    required property var board
    required property string installationId
    required property bool live
    property bool reviewRequired: false
    signal navigate(string path)

    readonly property string kind: Cards.kind(card)
    readonly property bool compact: card._whatCompact === true
    readonly property bool heading: kind === "heading"
    readonly property bool button: kind === "button"
    readonly property bool vertical: button || card.vertical === true
    readonly property bool interactive: live && !!board && !board.editing && kind !== "unsupported"
    readonly property string entity: kind === "unsupported" ? "" : Cards.entity(card)
    readonly property string mode: Cards.body(card, entity)
    readonly property string domain: entity.split(".")[0]
    readonly property string attribute: Cards.text(card.attribute)
    readonly property EntityWidget inlineWidget: content.status === Loader.Ready ? (content.item as EntityWidget) : null
    readonly property EntityWidget detailWidget: details.status === Loader.Ready ? (details.item as EntityWidget) : null
    // Keep only the editor shell when scrolled away. EntityWidget stops both
    // subscriptions, drops its live controls and clears any secret review fields.
    readonly property bool retainInline: content.sending || !!inlineWidget?.sessionState
    readonly property bool retainOffscreen: !!detailTarget || retainInline || !!message
    readonly property var row: mode ? inlineWidget?.displayRow || ({}) : feed.row
    readonly property string title: Cards.title(card, row, entity)
    readonly property string stateText: {
        if (!entity || card.hide_state || card.show_state === false || (button && !card.show_state)) return ""
        if (mode && !card.state_content && !attribute) return ""
        if (!live) return "—"
        if (!mode && !feed.online && !row.local) return qsTr("Offline")
        if (feed.limitReached) return qsTr("Waiting for subscription")
        if (row.available === false) return row.message || qsTr("Unavailable")
        if (!row.entity_id) return qsTr("Waiting…")
        return Cards.state(card, row)
    }
    readonly property color accent: Cards.ink(card, row, Theme.accent)
    readonly property bool inactive: row.available === false || row.state === "off" || row.state === "unavailable"
    readonly property string iconName: {
        if (card.show_icon === false) return ""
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
    readonly property int inset: heading || compact ? Theme.spaceS : Theme.spaceM
    implicitWidth: 260
    implicitHeight: kind === "divider" ? 1 : column.implicitHeight + 2 * inset
    radius: kind === "divider" ? 0 : Theme.cornerRadius * 1.5
    color: kind === "divider" ? Theme.separator : hover.hovered ? Theme.hover
        : heading || card._whatHeadingBadge ? "transparent" : Theme.surface
    border.color: face.activeFocus ? Theme.accent : heading || compact || kind === "divider" ? "transparent" : Theme.separator
    clip: true

    // Compact cards only need a state subscription until the user opens details.
    EntitySubscription {
        id: feed
        bridge: typeof backendManager !== "undefined" ? backendManager.homeAssistant : null
        binding: ({installationId: leaf.installationId, entityId: leaf.entity,
                   attribute: leaf.attribute || (leaf.card.state_content && leaf.card.state_content !== "state" ? "state" : "")})
        watching: leaf.live && !!leaf.entity && !leaf.mode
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
            const toggle = name === "tap_action" && (button || (icon && card.type === "tile"))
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
            Accessible.name: [leaf.title, leaf.stateText].filter(Boolean).join(" · ")
            Accessible.onPressAction: leaf.gesture("tap_action")
            Keys.onReturnPressed: event => { if (!event.isAutoRepeat) leaf.gesture("tap_action") }
            Keys.onSpacePressed: event => { if (!event.isAutoRepeat) leaf.gesture("tap_action") }
            HoverHandler { id: hover; parent: hitArea; enabled: face.actionable; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                parent: hitArea
                enabled: face.actionable
                longPressThreshold: 0.5
                onTapped: eventPoint => {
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
                    readonly property int side: leaf.vertical ? Math.min(90, Math.max(30, parseInt(leaf.card.icon_height) || 42))
                                                           : leaf.compact || leaf.heading || leaf.mode ? 28 : 40
                    implicitWidth: side
                    implicitHeight: side
                    radius: width / 2
                    color: leaf.heading || leaf.vertical ? "transparent" : Theme.wash(glyph.ink)
                    Glyph {
                        id: glyph
                        anchors.centerIn: parent
                        width: leaf.vertical ? circle.side : Math.round(circle.side * 0.61)
                        height: width
                        name: leaf.iconName || "mdi:shape-outline"
                        ink: leaf.inactive ? Theme.muted : leaf.accent
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 1
                    PanelLabel {
                        id: nameLabel
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        visible: !!text
                        text: leaf.title
                        color: Theme.ink
                        font.pixelSize: leaf.heading && leaf.card.heading_style !== "subtitle" ? Theme.fontHeading : Theme.fontBody
                        font.weight: Font.DemiBold
                        maximumLineCount: 1
                        horizontalAlignment: leaf.vertical ? Text.AlignHCenter : Text.AlignLeft
                        elide: Text.ElideRight
                    }
                    PanelLabel {
                        id: stateLabel
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        visible: !!text
                        text: leaf.stateText
                        font.pixelSize: !leaf.compact && ["sensor","entity"].includes(leaf.card.type) ? Theme.fontHeading : Theme.fontCaption
                        color: leaf.row.available === false ? Theme.warning : Theme.secondary
                        maximumLineCount: 2
                        horizontalAlignment: leaf.vertical ? Text.AlignHCenter : Text.AlignLeft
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

        PanelLabel {
            Layout.fillWidth: true
            visible: !!text
            text: leaf.warning
            color: Theme.warning
        }
        Loader {
            id: content
            property bool sending: false
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: leaf.inlineWidget?.reviewing ? 208 : Cards.bodyHeight(leaf.mode, leaf.domain)
            visible: !!leaf.mode
            active: !!leaf.mode && (leaf.live || leaf.retainInline)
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
                    display: {installationId: leaf.installationId, entityId: leaf.entity,
                              reviewRequired: leaf.reviewRequired, attribute: leaf.attribute},
                    gaugeMin: Number.isFinite(leaf.card.min) ? leaf.card.min : 0,
                    gaugeMax: Number.isFinite(leaf.card.max) ? leaf.card.max : 100,
                    decimals: leaf.card.precision, iconColor: String(leaf.accent)
                })
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: !!leaf.confirmation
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
                    onClicked: {
                        const pending = leaf.confirmation
                        leaf.confirmation = null
                        if (pending) leaf.perform(pending.config, pending.request)
                    }
                }
                QuietButton { compact: true; text: qsTr("Cancel"); onClicked: leaf.clearInteraction() }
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
                definition: ({kind: "HaEntity", control: true})
                widgetSettings: ({display: {installationId: leaf.installationId, entityId: leaf.detailTarget,
                                            entityName: leaf.detailTarget, reviewRequired: leaf.reviewRequired}})
                onActionCompleted: ok => {
                    if (ok && leaf.dispatchOnly && !reviewing) leaf.clearInteraction()
                }
                onReviewingChanged: if (reviewing) leaf.dispatchOnly = false
            }
        }
        QuietButton {
            visible: leaf.detailsVisible
            compact: true
            enabled: !leaf.detailWidget?.pending
            text: qsTr("Close details")
            onClicked: leaf.clearInteraction()
        }
    }
}

