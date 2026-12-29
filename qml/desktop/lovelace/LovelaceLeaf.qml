pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"
import "../widgets/homeassistant/Bindings.js" as Bindings
import "../widgets/homeassistant/details/Graph.js" as Graph
import "LeafCards.js" as Cards
import "Community.js" as Community

Rectangle {
    id: leaf
    objectName: "lovelaceLeaf-" + entity
    required property var card
    required property var board
    required property string installationId
    required property bool live
    property bool prepareInline: false
    property bool reviewRequired: false
    signal navigate(string path)

    readonly property string kind: Cards.kind(card)
    readonly property bool compact: card._whatCompact === true
    readonly property bool heading: kind === "heading"
    readonly property bool button: kind === "button"
    readonly property bool vertical: button ? !buttonStyle?.horizontal : card.vertical === true || card.layout === "vertical"
    readonly property bool trailingState: !!buttonStyle?.trailing && !!title && !!stateText && width >= 145
        && column.width >= (iconName ? (buttonStyle.iconBox || 28) + (buttonStyle.columnGap ?? Theme.spaceS) : 0)
            + (buttonStyle.columnGap ?? Theme.spaceXs) + 72
    readonly property bool flexibleState: trailingState && !!buttonStyle?.flexibleState && !buttonStyle.label
    readonly property bool interactive: enabled && live && !!board && !board.editing && kind !== "unsupported"
        && !Community.protectedButton(card)
    readonly property string entity: kind === "unsupported" ? "" : Cards.entity(card)
    readonly property string mode: Cards.body(card, entity)
    readonly property bool titleBelow: card._whatBlind === true && entity.startsWith("cover.")
        && mode === "auto" && card.title_position === "bottom"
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
    readonly property bool reusable: !retainOffscreen && !face.activeFocus && !circle.activeFocus && !tap.pressed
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
    // Compare grants only during a gesture. Ordinary state updates should
    // not serialize the action list on every visible card.
    function checkConfirmation(target) {
        const pending = confirmation
        if (!pending?.request) return
        if (!target?.entity_id || pending.request.entity !== target.entity_id) {
            if (pending.grant !== undefined) clearInteraction()
            return
        }
        const grant = JSON.stringify((target.actions || []).filter(action => action.id === pending.request.service))
        if (pending.grant === undefined) pending.grant = grant
        else if (pending.grant !== grant) clearInteraction()
    }
    onRowChanged: {
        if (row.entity_id && observedRegistry !== (row.registry_id || "")) {
            observedRegistry = row.registry_id || "";
            clearInteraction();
        } else if ((tap.pressed || singleTap.running) && tap.grants !== JSON.stringify(row.actions || [])) {
            // A press or delayed action cannot span withdrawal and regrant.
            clearInteraction();
        } else if (confirmation?.request?.entity === entity) checkConfirmation(row);
    }
    // Keep the ordinary entity fallback for older servers, unapproved imports
    // and any template rejected by the integration. Only watch visible cards.
    component CaptionWatch: EntitySubscription {
        required property var modelData
    }
    ReadyRepeater {
        id: labels
        model: leaf.card._whatTemplates?.length && leaf.live && !leaf.reviewRequired && !leaf.board?.editing
            ? Community.captionFields(leaf.card) : null
        delegate: CaptionWatch {
            bridge: feed.bridge
            binding: ({installationId: leaf.installationId, template: modelData.source})
            watching: leaf.live && !leaf.reviewRequired && !leaf.board?.editing
        }
    }
    readonly property var captionValues: {
        const values = {};
        for (const watcher of labels.readyItems) {
            if (!watcher?.configured || !watcher.online || watcher.row?.available !== true) continue;
            const name = watcher.modelData.name;
            if (["primary","secondary","icon"].includes(name))
                values[name] = String(watcher.row.state ?? "").trim().slice(0,1024);
        }
        return values;
    }
    // Only a change of the matching rule can change the static face. Avoid
    // rebuilding the style and relaying out the button on every sensor update.
    readonly property int buttonRule: card._whatButton === true && card.state ? Community.buttonRule(card, row) : -1
    readonly property var buttonStyle: card._whatButton === true ? Community.buttonFace(card, buttonRule, Theme) : null
    readonly property bool sensorRing: button && card._whatSensorRing === true
    readonly property real buttonScale: button && card._whatButton === true ? Cards.pictureProportion(card) : 0
    readonly property real buttonHeight: buttonScale ? Math.min(540, Math.round(width * buttonScale)) : 0
    function letterCase(style) {
        if (style === "uppercase") return Font.AllUppercase
        if (style === "lowercase") return Font.AllLowercase
        if (style === "capitalize") return Font.Capitalize
        return Font.MixedCase
    }
    readonly property var readingIds: card._whatButton === true && card.custom_fields
        && typeof card.custom_fields === "object" && !(card.custom_fields instanceof Array)
        && typeof backendManager !== "undefined"
        ? backendManager.lovelaceButtonReadings(card.custom_fields) : []
    readonly property string title: captionValues.primary ?? (buttonStyle?.title && card.show_name !== false ? buttonStyle.title
        : Cards.title(card, row, entity))
    readonly property string stateText: {
        if (captionValues.secondary !== undefined) return captionValues.secondary
        if (card._whatSecondary) return card._whatSecondary
        if (captionValues.primary !== undefined) return ""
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
        if (captionValues.icon === "") return ""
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
        return ""
    }
    readonly property int inset: card._whatChipSize === "small" ? Theme.spaceXs
        : buttonStyle?.verticalStack && buttonStyle.iconRow && buttonStyle.minHeight
            ? Math.max(2, Math.min(Theme.spaceS, Math.floor((buttonStyle.minHeight
                - buttonStyle.iconRow - buttonStyle.firstRow - buttonStyle.secondRow - 1) / 2)))
        : heading || compact || buttonStyle?.horizontal || buttonStyle?.minHeight ? Theme.spaceS : Theme.spaceM
    // Preserve space for the leading icon and a short caption on narrow cards.
    // The padding belongs to the content, never to the primary gesture target.
    readonly property var padding: buttonStyle?.padding ?? null
    readonly property real relativePadding: padding?.fraction === undefined ? inset
        : Math.min(32, Math.max(0, width) * padding.fraction)
    readonly property real paddingLimit: !padding ? inset : Math.max(0, (width - (vertical
        ? buttonStyle.iconBox || 28 : 44 + (iconName ? (buttonStyle.iconBox || 28)
            + (buttonStyle.columnGap ?? Theme.spaceS) : 0))) / 2)
    readonly property real topInset: padding?.top ?? relativePadding
    readonly property real bottomInset: padding?.bottom ?? relativePadding
    implicitWidth: 260
    implicitHeight: kind === "divider" ? 1 : Math.max(buttonHeight, buttonStyle?.minHeight || 0,
        column.implicitHeight + topInset + bottomInset)
    radius: kind === "divider" ? 0 : buttonStyle?.radiusFraction != null
        ? Math.max(0, Math.min(width,height)) * buttonStyle.radiusFraction
        : buttonStyle?.radius ?? Theme.cornerRadius * 1.5
    color: kind === "divider" ? Theme.separator : hover.hovered ? Theme.hover
        : heading || card._whatHeadingBadge || card._whatClear ? "transparent" : buttonStyle?.background || Theme.surface
    border.width: face.activeFocus ? Theme.focusStroke : 1
    border.color: face.activeFocus ? Theme.focusRing : heading || compact || kind === "divider" || card._whatClear ? "transparent" : buttonStyle?.border || Theme.cardEdge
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
    function supportsTap(icon) {
        const config = gestureConfig("tap_action", icon)
        return config === undefined ? !!entity : !!config && config.action !== "none"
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
        // A state lookup is a display dependency, never an implicit control target.
        if (config?.action === "toggle" && card._whatInferredEntity) {
            message = qsTr("Set the card’s entity before using Toggle.")
            return
        }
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
            if (request) checkConfirmation(request.entity === entity ? row : detailWidget?.actionRow)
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
        y: leaf.titleBelow ? column.y + face.y - Theme.spaceXs : 0
        height: leaf.titleBelow ? face.height + 2 * Theme.spaceXs
                : leaf.mode || leaf.confirmation || leaf.detailsVisible
                ? Math.min(leaf.height, column.y + face.height + Theme.spaceXs) : leaf.height
    }

    GridLayout {
        id: column
        columns: 1
        x: Math.min(leaf.paddingLimit, leaf.padding?.left ?? leaf.relativePadding)
        width: Math.max(0, leaf.width - x - Math.min(leaf.paddingLimit, leaf.padding?.right ?? leaf.relativePadding))
        y: leaf.topInset + Math.max(0, (leaf.height - implicitHeight - leaf.topInset - leaf.bottomInset) / 2)
        rowSpacing: Theme.spaceS

        ColumnLayout {
            id: face
            Layout.column: 0
            Layout.row: leaf.titleBelow ? 4 : 0
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: Theme.spaceS
            visible: leaf.kind !== "divider"
            readonly property bool actionable: leaf.interactive && (!!leaf.entity || !!leaf.card.tap_action
                || !!leaf.card.icon_tap_action || !!leaf.card.hold_action || !!leaf.card.double_tap_action
                || !!leaf.card.icon_hold_action || !!leaf.card.icon_double_tap_action)
            // Qt cannot remove the current focus item from the tab order.
            // Release focus first if the card loses its tap action in-place.
            readonly property bool acceptsTap: actionable && leaf.supportsTap(false)
            activeFocusOnTab: acceptsTap || activeFocus
            onAcceptsTapChanged: if (!acceptsTap && focus) focus = false
            Accessible.role: acceptsTap ? Accessible.Button : Accessible.StaticText
            Accessible.name: [leaf.title || leaf.row.name || leaf.entity, leaf.buttonStyle?.label, leaf.stateText]
                .filter(Boolean).join(" · ") || qsTr("Card action")
            function activate() {
                if (acceptsTap) leaf.dispatchGesture("tap_action", false)
            }
            Accessible.onPressAction: activate()
            Keys.onReturnPressed: event => { if (!event.isAutoRepeat) activate() }
            Keys.onEnterPressed: event => { if (!event.isAutoRepeat) activate() }
            Keys.onSpacePressed: event => { if (!event.isAutoRepeat) activate() }
            HoverHandler { id: hover; parent: hitArea; enabled: face.actionable; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                id: tap
                property bool targetChangedDuringPress: false
                property string grants: ""
                onPressedChanged: if (pressed) {
                    targetChangedDuringPress = false
                    grants = JSON.stringify(leaf.row.actions || [])
                }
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

            Loader {
                id: ring
                active: leaf.sensorRing
                visible: active
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: Math.max(76, leaf.buttonHeight - leaf.topInset - leaf.bottomInset
                    - (readings.active ? readings.implicitHeight + column.rowSpacing : 0))
                sourceComponent: LovelaceSensorRing {
                    sample: leaf.live && !leaf.reviewRequired && !leaf.board?.editing
                            && (feed.online || leaf.row.local === true) ? leaf.row : ({})
                    caption: leaf.card.name || sample.name || ""
                    accent: leaf.accent
                }
            }
            GridLayout {
                visible: !!leaf.iconName || !!leaf.title || !!leaf.stateText || !!leaf.buttonStyle?.label
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                columns: leaf.vertical ? 1 : 2
                rowSpacing: leaf.buttonStyle?.iconRow ? 0 : Theme.spaceXs
                columnSpacing: leaf.buttonStyle?.columnGap ?? Theme.spaceS
                Rectangle {
                    id: circle
                    objectName: "lovelaceIcon"
                    visible: !!leaf.iconName
                    readonly property bool acceptsTap: visible && face.actionable
                        && (leaf.card.type === "tile" || leaf.card.icon_tap_action !== undefined)
                        && leaf.supportsTap(true)
                    activeFocusOnTab: acceptsTap || activeFocus
                    onAcceptsTapChanged: if (!acceptsTap && focus) focus = false
                    border.width: activeFocus ? Theme.focusStroke : 0
                    border.color: Theme.focusRing
                    Accessible.ignored: !acceptsTap
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("%1 icon").arg(leaf.title || leaf.row.name || leaf.entity || qsTr("Card"))
                    function activate() {
                        if (acceptsTap) leaf.dispatchGesture("tap_action", true)
                    }
                    Accessible.onPressAction: activate()
                    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) activate() }
                    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) activate() }
                    Keys.onSpacePressed: event => { if (!event.isAutoRepeat) activate() }
                    Layout.alignment: Qt.AlignHCenter | (leaf.buttonStyle?.cellVertical || Qt.AlignVCenter)
                    readonly property int side: leaf.card._whatChipSize === "small" ? 22 : leaf.buttonStyle?.iconBox
                        || (leaf.buttonStyle?.iconRow ? Math.max(16, Math.min(90,leaf.buttonStyle.iconRow)) : 0) || (leaf.vertical
                        ? Math.min(90, Math.max(30, parseInt(leaf.card.icon_height) || 42))
                        : leaf.compact || leaf.heading || leaf.mode || leaf.button ? 28 : 40)
                    // Reserve a leading grid track with margins. Only the
                    // actual icon cell should handle a separate icon action.
                    readonly property real spare: {
                        const track = leaf.buttonStyle?.iconTrack
                        if (!track || track <= side || leaf.width < 145) return 0
                        const reserve = leaf.trailingState ? 72 + (leaf.buttonStyle.columnGap ?? Theme.spaceXs) : 44
                        return Math.max(0, Math.min(track, column.width - reserve - (leaf.buttonStyle.columnGap ?? Theme.spaceS)) - side)
                    }
                    Layout.leftMargin: leaf.buttonStyle?.cellAlign === Qt.AlignLeft ? 0
                        : leaf.buttonStyle?.cellAlign === Qt.AlignRight ? spare : spare / 2
                    Layout.rightMargin: spare - Layout.leftMargin
                    // Preserve the smaller icon hit region inside a taller row.
                    readonly property real extraHeight: Math.max(0, (leaf.buttonStyle?.iconRow || 0) - implicitHeight)
                    Layout.topMargin: leaf.buttonStyle?.cellVertical === Qt.AlignTop ? 0
                        : leaf.buttonStyle?.cellVertical === Qt.AlignBottom ? extraHeight : extraHeight / 2
                    Layout.bottomMargin: extraHeight - Layout.topMargin
                    implicitWidth: side
                    implicitHeight: leaf.buttonStyle?.iconBoxHeight || side
                    radius: Math.min(width / 2, height / 2, leaf.buttonStyle?.cellRadius ?? Infinity)
                    color: leaf.buttonStyle?.iconFill || (leaf.heading || leaf.vertical || leaf.button ? "transparent" : Theme.wash(glyph.ink))
                    Glyph {
                        id: glyph
                        objectName: "lovelaceGlyph"
                        readonly property real edge: Math.min(circle.width, circle.height)
                        width: Math.min(edge, leaf.buttonStyle?.iconSize || (leaf.vertical ? edge : Math.round(edge * 0.61)))
                        height: width
                        readonly property real alignedX: leaf.buttonStyle?.iconAlign === Qt.AlignLeft ? 0
                            : leaf.buttonStyle?.iconAlign === Qt.AlignRight ? circle.width - width : (circle.width - width) / 2
                        readonly property real alignedY: leaf.buttonStyle?.iconVertical === Qt.AlignTop ? 0
                            : leaf.buttonStyle?.iconVertical === Qt.AlignBottom ? circle.height - height : (circle.height - height) / 2
                        x: Math.max(0, Math.min(circle.width - width, alignedX + (leaf.buttonStyle?.iconOffset?.x || 0)))
                        y: Math.max(0, Math.min(circle.height - height, alignedY + (leaf.buttonStyle?.iconOffset?.y || 0)))
                        name: leaf.iconName || "mdi:shape-outline"
                        ink: leaf.inactive && !leaf.buttonStyle?.ink ? Theme.muted : leaf.accent
                    }
                }
                GridLayout {
                    id: captions
                    readonly property int first: leaf.buttonStyle?.firstRow || 0
                    readonly property int second: leaf.buttonStyle?.secondRow || 0
                    readonly property int combined: first + second + (first && second ? rowSpacing : 0)
                    readonly property bool stretch: !!leaf.buttonStyle?.horizontal
                    Layout.fillWidth: true
                    Layout.fillHeight: stretch
                    Layout.minimumWidth: 0
                    flow: GridLayout.TopToBottom
                    rows: leaf.trailingState ? 2 : 3
                    rowSpacing: 1
                    columnSpacing: leaf.buttonStyle?.columnGap ?? Theme.spaceXs
                    PanelLabel {
                        objectName: "lovelaceName"
                        Layout.rowSpan: leaf.trailingState && !leaf.buttonStyle?.label ? 2 : 1
                        Layout.fillWidth: !leaf.flexibleState
                        Layout.maximumWidth: leaf.flexibleState ? Math.max(44, leaf.width * 0.44) : Infinity
                        Layout.fillHeight: captions.stretch
                        Layout.minimumHeight: (leaf.trailingState && !leaf.buttonStyle?.label ? captions.combined : captions.first) || -1
                        Layout.minimumWidth: 0
                        visible: !!text
                        text: leaf.title
                        topPadding: leaf.buttonStyle?.nameTop || 0
                        bottomPadding: leaf.buttonStyle?.nameBottom || 0
                        font.capitalization: leaf.letterCase(leaf.buttonStyle?.nameCase)
                        color: leaf.buttonStyle?.nameInk || Theme.ink
                        font.pixelSize: leaf.buttonStyle?.nameSize || (leaf.mode === "details/HistoryTile.qml" && Number.isFinite(leaf.card.font_size_header)
                            ? Math.min(32, Math.max(10, leaf.card.font_size_header))
                            : leaf.heading && leaf.card.heading_style !== "subtitle" ? Theme.fontHeading : Theme.fontBody)
                        font.weight: leaf.buttonStyle?.nameWeight || Font.DemiBold
                        font.letterSpacing: leaf.buttonStyle?.nameSpacing || 0
                        verticalAlignment: leaf.buttonStyle?.nameVertical || Text.AlignVCenter
                        maximumLineCount: leaf.compact && !leaf.card._whatHeadingBadge ? 2 : 1
                        horizontalAlignment: leaf.buttonStyle?.nameAlign || (leaf.vertical ? Text.AlignHCenter : Text.AlignLeft)
                        elide: Text.ElideRight
                    }
                    PanelLabel {
                        objectName: "lovelaceLabel"
                        visible: !!text
                        Layout.fillWidth: true
                        Layout.fillHeight: captions.stretch
                        Layout.minimumHeight: (leaf.title ? captions.second : captions.first) || -1
                        Layout.minimumWidth: 0
                        text: leaf.buttonStyle?.label || ""
                        font.capitalization: leaf.letterCase(leaf.buttonStyle?.labelCase)
                        font.pixelSize: leaf.buttonStyle?.labelSize || Theme.fontCaption
                        font.weight: leaf.buttonStyle?.labelWeight || Font.Normal
                        font.letterSpacing: leaf.buttonStyle?.labelSpacing || 0
                        verticalAlignment: leaf.buttonStyle?.labelVertical || Text.AlignVCenter
                        color: leaf.buttonStyle?.labelInk || Theme.secondary
                        horizontalAlignment: leaf.buttonStyle?.labelAlign || (leaf.vertical ? Text.AlignHCenter : Text.AlignLeft)
                        elide: Text.ElideRight
                    }
                    PanelLabel {
                        id: stateLabel
                        objectName: "lovelaceState"
                        topPadding: leaf.buttonStyle?.statePadding?.top ?? 0
                        bottomPadding: leaf.buttonStyle?.statePadding?.bottom ?? 0
                        leftPadding: leaf.buttonStyle?.statePadding?.left ?? 0
                        rightPadding: leaf.buttonStyle?.statePadding?.right ?? 0
                        Layout.fillWidth: !leaf.trailingState || leaf.flexibleState
                        Layout.fillHeight: captions.stretch
                        Layout.minimumHeight: (leaf.trailingState ? captions.combined
                            : leaf.title && leaf.buttonStyle?.label ? 0
                            : leaf.title || leaf.buttonStyle?.label ? captions.second : captions.first) || -1
                        Layout.maximumWidth: leaf.trailingState && !leaf.flexibleState ? Math.max(44, leaf.width * 0.39) : Infinity
                        Layout.rowSpan: leaf.trailingState ? 2 : 1
                        Layout.minimumWidth: 0
                        visible: !!text
                        readonly property int lines: {
                            if (leaf.trailingState) return 1
                            if (!leaf.captionValues.secondary && !leaf.card._whatSecondary) return 2
                            const limit = leaf.card._whatSecondaryLines
                            return limit === 1 || limit === 4 ? limit : 2
                        }
                        text: lines === 1 ? leaf.stateText.replace(/\r\n|[\r\n\u2028\u2029]/g, " ") : leaf.stateText
                        readonly property bool featured: !leaf.compact && ["sensor","entity"].includes(leaf.card.type)
                        font.pixelSize: leaf.buttonStyle?.stateSize || (featured ? Theme.fontReading : Theme.fontBody)
                        font.capitalization: leaf.letterCase(leaf.buttonStyle?.stateCase)
                        font.weight: leaf.buttonStyle?.stateWeight || (featured ? Font.DemiBold : Font.Normal)
                        font.letterSpacing: leaf.buttonStyle?.stateSpacing || 0
                        verticalAlignment: leaf.buttonStyle?.stateVertical || Text.AlignVCenter
                        font.features: ({"tnum": 1})
                        color: leaf.row.available === false ? Theme.warning : leaf.buttonStyle?.valueInk || (featured ? Theme.ink : Theme.secondary)
                        maximumLineCount: lines
                        wrapMode: lines === 1 ? Text.NoWrap : Text.Wrap
                        horizontalAlignment: leaf.buttonStyle?.stateAlign || (leaf.trailingState ? Text.AlignRight : leaf.vertical ? Text.AlignHCenter : Text.AlignLeft)
                        elide: Text.ElideRight
                        Loader {
                            active: !!leaf.buttonStyle?.stateFill && stateLabel.visible
                            z: -1
                            // Ordinary sensor updates need no badge layout.
                            width: active ? Math.min(stateLabel.width, Math.ceil(stateLabel.contentWidth)
                                + stateLabel.leftPadding + stateLabel.rightPadding) : 0
                            height: active ? Math.min(stateLabel.height, Math.ceil(stateLabel.contentHeight)
                                + stateLabel.topPadding + stateLabel.bottomPadding) : 0
                            x: !active ? 0 : stateLabel.effectiveHorizontalAlignment === Text.AlignRight ? stateLabel.width - width
                                : stateLabel.effectiveHorizontalAlignment === Text.AlignHCenter ? (stateLabel.width - width) / 2 : 0
                            y: !active ? 0 : stateLabel.verticalAlignment === Text.AlignBottom ? stateLabel.height - height
                                : stateLabel.verticalAlignment === Text.AlignVCenter ? (stateLabel.height - height) / 2 : 0
                            sourceComponent: Rectangle {
                                objectName: "lovelaceStateBadge"
                                radius: Math.min(width / 2, height / 2, leaf.buttonStyle?.stateRadius ?? 0)
                                color: leaf.buttonStyle?.stateFill || "transparent"
                            }
                        }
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
            Layout.column: 0
            Layout.row: 1
            active: leaf.readingIds.length > 0
            visible: active
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            sourceComponent: Grid {
                id: readingGrid
                readonly property bool compact: leaf.sensorRing && leaf.readingIds.length <= 3 && width >= 180
                columns: compact ? leaf.readingIds.length : width >= 380 ? 2 : 1
                spacing: Theme.spaceXs
                Repeater {
                    model: leaf.readingIds
                    delegate: Item {
                        id: metric
                        required property string modelData
                        objectName: "communityReading-" + modelData
                        width: Math.max(0, (readings.width - (readingGrid.columns - 1) * readingGrid.spacing) / readingGrid.columns)
                        height: 40
                        readonly property var sample: watch.row
                        readonly property bool valid: watch.online && !!sample.entity_id && sample.available !== false
                        readonly property string value: valid ? Cards.state({},sample) : "—"
                        readonly property bool percent: valid && sample.unit === "%" && sample.state != null
                            && String(sample.state).trim() !== "" && Number.isFinite(+sample.state)
                        EntitySubscription {
                            id: watch
                            bridge: feed.bridge
                            binding: ({installationId:leaf.installationId, entityId:metric.modelData})
                            watching: leaf.live && !leaf.reviewRequired && !leaf.board?.editing
                        }
                        Text {
                            anchors.left: parent.left
                            anchors.right: readingGrid.compact ? parent.right : measure.left
                            anchors.rightMargin: readingGrid.compact ? 0 : Theme.spaceXs
                            horizontalAlignment: readingGrid.compact ? Text.AlignHCenter : Text.AlignLeft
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
                            width: readingGrid.compact ? parent.width : Math.min(implicitWidth, parent.width * 0.46)
                            y: readingGrid.compact ? 16 : 0
                            horizontalAlignment: readingGrid.compact ? Text.AlignHCenter : Text.AlignRight
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 10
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
                            anchors.bottomMargin: readingGrid.compact ? 0 : 5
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
            Layout.column: 0
            Layout.row: 2
            Layout.fillWidth: true
            visible: !!text
            text: leaf.warning
            color: Theme.warning
        }
        Loader {
            Layout.column: 0
            Layout.row: 3
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            active: leaf.live && leaf.card._whatDisplays === true && leaf.row.available === true
                    && !!leaf.row.display_layout?.length
            visible: active
            sourceComponent: DisplayPreview { screens: leaf.row.display_layout || [] }
        }
        Loader {
            id: content
            Layout.column: 0
            Layout.row: leaf.titleBelow ? 0 : 4
            property bool sending: false
            // Reserve the same space before and after the live widget loads.
            // A graph may omit individual labels or truncate a long series list.
            readonly property var graphOptions: leaf.mode === "details/HistoryTile.qml"
                ? Graph.configuration(leaf.card, "", String(leaf.accent), leaf.card.precision ?? leaf.card.decimals) : null
            readonly property real pictureScale: leaf.mode === "details/CameraTile.qml"
                ? Cards.pictureProportion(leaf.card) : 0
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: {
                if (leaf.inlineWidget?.reviewing) return 208;
                if (pictureScale) {
                    const target = leaf.card._whatCameraStatic === true
                        ? leaf.width * pictureScale - leaf.topInset - leaf.bottomInset - face.implicitHeight - column.rowSpacing
                        : column.width * pictureScale;
                    return Math.round(Math.max(80, Math.min(1080, target)));
                }
                if (!graphOptions) return Cards.bodyHeight(leaf.mode, leaf.domain);
                const rows = graphOptions.rows;
                const legends = rows.filter(row => row.legend).length;
                const columns = Math.max(1, Math.floor(column.width / 110));
                const chart = Math.max(60, Math.min(500, Number.isFinite(leaf.card.height) ? leaf.card.height : 116));
                return chart + (rows.some(row => row.showState) ? 38 : 0)
                    + 25 * Math.ceil(legends / columns)
                    + (graphOptions.showStats || graphOptions.requested > rows.length ? 24 : 0);
            }
            visible: !!leaf.mode
            active: !!leaf.mode && (leaf.live || leaf.retainInline || leaf.prepareInline)
            // Stay asynchronous while scrolling into controls further down
            // the page, including those outside the initial preparation area.
            asynchronous: !!leaf.board?.isDashboard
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
                    graph: content.graphOptions ? leaf.card : undefined,
                    graphOptions: content.graphOptions,
                    presentation: leaf.mode === "auto" ? leaf.card : undefined,
                    cameraFps: leaf.inlineEntity.startsWith("camera.")
                        ? (leaf.card.camera_view === "live" ? 24 : 1) : undefined,
                    cameraManual: leaf.card._whatCameraManual === true,
                    cameraStatus: leaf.card._whatCameraStatus,
                    cameraFit: leaf.card.fit_mode,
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
                onActionRowChanged: if (leaf.confirmation?.request?.entity === leaf.detailTarget)
                    leaf.checkConfirmation(actionRow)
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

