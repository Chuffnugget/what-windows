pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import WHAT.Desktop
import "../controls"
import "../widgets/homeassistant"
import "LovelaceLayout.js" as Engine
import "Community.js" as Community

DesktopCardItem {
    id: root
    required property var card
    required property var board
    required property string installationId
    required property bool live
    property bool reviewRequired: false
    property var path: []
    property var navigationPath: path
    property bool section: false
    property int depth: 0
    property var viewport: null
    property real originX: 0
    property real originY: 0
    signal navigate(string path)
    signal editCard(var path)

    readonly property var adapted: section ? card : Community.adapt(card)
    readonly property bool switched: adapted.type === "state-choice" && card.type === "custom:state-switch"
    readonly property string stateChoice: {
        if (!switched) return "";
        const options = Object.keys(adapted.states);
        if (editing) return options[0] || "";
        const feed = switchWatch.item;
        if (!feed || !feed.online || !feed.row.entity_id || feed.row.available === false) return "";
        const value = String(feed.row.state);
        return options.includes(value) ? value : options.includes(adapted.default) ? adapted.default : "";
    }
    readonly property var presentation: switched ? {
        type:"vertical-stack", _whatDerived:true,
        cards:stateChoice && adapted.states[stateChoice]?.type ? [adapted.states[stateChoice]] : []
    } : adapted
    readonly property string mode: Engine.container(presentation, section)
    readonly property bool editing: !!board?.editing && enabled
    pageViewport: !mode && visible && enabled ? (viewport as DesktopPageViewport) : null
    pageOrigin: Qt.point(originX, originY)
    readonly property bool inView: {
        if (mode || !visible || !enabled) return false;
        if (!viewport) return true;
        if (pageViewport) return intersectsPage;
        const area = viewport.bounds;
        const top = area?.y ?? viewport.contentY;
        const left = area?.x ?? viewport.contentX;
        return originY < top + (area?.height ?? viewport.height) && originY + Math.max(1, height) > top
            && (left === undefined || (originX < left + (area?.width ?? viewport.width)
                && originX + Math.max(1, width) > left));
    }
    readonly property var conditions: {
        const rules = card.visibility === undefined ? [] :
            card.visibility instanceof Array ? Array.from(card.visibility) : [null];
        if (adapted.type === "conditional")
            rules.push(...(card.conditions instanceof Array ? Array.from(card.conditions) : [null]));
        return rules;
    }
    readonly property var filterIds: !editing && !reviewRequired && installationId
        ? Community.fixedMatches(card) : null
    readonly property var dependencies: Engine.conditionEntities(conditions, filterIds)
    // A single predicate larger than the installation's entire watch budget
    // can never complete. Keep that budget free for the rest of the board.
    readonly property bool oversized: dependencies.length > 128
    readonly property bool retainOffscreen: !!body.item?.retainOffscreen
    readonly property bool capacityMiss: {
        if (oversized || switchWatch.item?.limitReached) return true;
        for (const watcher of subscriptions.readyItems)
            if (watcher?.limitReached) return true;
        return false;
    }
    readonly property bool matches: {
        if (oversized) return false;
        if (!conditions.length && !filterIds) return true;
        const states = new Map();
        for (const watcher of subscriptions.readyItems) {
            if (watcher && (watcher.online || watcher.row.local) && watcher.row.entity_id)
                states.set(watcher.binding.entityId, watcher.row);
        }
        if (filterIds && !filterIds.some(id => {
            const row = states.get(id);
            return row?.entity_id === id && !!row.domain && row.state_present !== false;
        })) return false;
        // A standalone card has no page viewport. Its own height depends
        // on this decision, so use the hosting window for screen queries.
        return conditions.every(condition => Engine.testCondition(condition, states,
            viewport?.screenWidth ?? viewport?.width ?? root.Window.window?.width ?? 0,
            viewport?.screenHeight ?? viewport?.height ?? root.Window.window?.height ?? 0) === true);
    }
    readonly property bool catalogue: presentation.type === "community-entities" && ["custom:auto-entities","custom:volcano-hybrid-card","custom:device-card"].includes(card.type)
    readonly property bool grouped: catalogue || ["entities", "glance", "graphs", "picture"].includes(mode)
    readonly property int inset: grouped ? Theme.spaceS : 0
    readonly property string title: mode === "heading-badges" || mode === "expandable" ? ""
        : mode && card.type === "entity-filter" && typeof card.card?.title === "string"
        ? card.card.title : (catalogue || mode) && typeof presentation.title === "string" ? presentation.title : ""
    readonly property bool hideEmpty: card.type === "entity-filter" && card.show_empty === false
        && body.item?.implicitHeight === 0 && !editing

    // A collapsed stack hides its children until they report a height.
    readonly property bool protectedButton: Community.protectedButton(card)
    readonly property real noticeHeight: capacityMiss || protectedButton ? statusLine.implicitHeight + Theme.spaceS : 0
    implicitHeight: noticeHeight + (body.showing && !hideEmpty ? (body.item?.implicitHeight ?? 0) + heading.height + inset * 2 : 0)
    visible: matches || editing || capacityMiss

    Loader {
        id: switchWatch
        active: root.switched && root.live && !root.editing && root.matches && !root.reviewRequired
        sourceComponent: EntitySubscription {
            bridge: typeof backendManager === "undefined" ? null : backendManager.homeAssistant
            binding: ({installationId:root.installationId,entityId:root.adapted.entity})
            watching: true
        }
    }
    ReadyRepeater {
        id: subscriptions
        model: root.dependencies.length && root.live && !root.editing && !root.oversized ? root.dependencies : null
        delegate: EntitySubscription {
            required property var modelData
            bridge: typeof backendManager === "undefined" ? null : backendManager.homeAssistant
            binding: ({installationId: root.installationId, entityId: modelData.entityId, attribute: modelData.attribute})
            // Keep the predicate alive while the card is collapsed so a future
            // state change can bring it back. The content itself is unloaded.
            watching: root.live && !root.editing
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: root.grouped
        color: Theme.surface
        border.color: Theme.cardEdge
        radius: Theme.cornerRadius * 1.5
    }
    Text {
        id: statusLine
        width: root.width
        visible: root.capacityMiss || root.protectedButton
        wrapMode: Text.Wrap
        font.family: Theme.fontFamily
        color: Theme.warning
        text: root.oversized ? qsTr("Use at most 128 different entities to check visibility.")
            : root.protectedButton ? qsTr("Read-only button · use Home Assistant Web for its template or lock.")
            : qsTr("Waiting for capacity to check visibility.")
    }
    Text {
        id: heading
        y: root.noticeHeight
        x: root.inset + Theme.spaceS
        width: Math.max(0, root.width - x * 2)
        height: text ? implicitHeight + Theme.spaceL : 0
        text: root.title
        textFormat: Text.PlainText
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        font.family: Theme.fontFamily
        font.pixelSize: root.section ? Theme.fontHeading : Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.ink
    }
    Loader {
        id: body
        readonly property bool showing: root.matches || root.editing
        readonly property bool conditional: (root.mode === "conditional" || !!root.filterIds)
            && !!root.viewport?.tabCache && !root.editing
        property int held: 0
        function release() {
            if (!held) return;
            const cache = root.viewport?.tabCache;
            if (cache) cache.conditionalBudget += held;
            held = 0;
        }
        // A predicate temporarily loses its readings on leaving the page.
        // Retain only the small, inert layout across that gap. A real state
        // change, an editor session or replacing the card discards it.
        onLoaded: {
            if (conditional && root.live && root.matches && !root.reviewRequired)
                held = root.viewport.tabCache.holdConditional(root.card);
        }
        onShowingChanged: if (!showing && (root.live || root.retainOffscreen)) release()
        Component.onDestruction: release()
        enabled: showing && !root.protectedButton
        visible: showing
        x: root.inset
        y: root.inset + heading.height + root.noticeHeight
        width: Math.max(0, root.width - root.inset * 2)
        height: Math.max(0, root.height - y - root.inset)
        active: showing || held > 0
        // A single state reply can reveal many nested graphs and controls.
        // Let the window incubate those trees between frames on the grid.
        asynchronous: conditional
        sourceComponent: root.depth > 32 ? nestedLimit : root.catalogue ? catalogueRows
            : root.presentation.type === "desktop-clock" ? clock : root.mode ? container : leaf
    }
    onCardChanged: body.release()
    onInstallationIdChanged: body.release()
    onReviewRequiredChanged: body.release()
    Component {
        id: nestedLimit
        PanelLabel { text: qsTr("This card is nested too deeply."); color: Theme.warning }
    }
    Component {
        id: clock
        Rectangle {
            id: dial
            objectName: "communityClock"
            implicitHeight: digits.implicitHeight + Theme.spaceL * 2
            color: Theme.surface
            border.color: Theme.cardEdge
            radius: Theme.cornerRadius * 1.5
            property date now: new Date()
            readonly property var format: root.card.timeFormat
            readonly property bool seconds: !!format?.second
            Timer {
                running: root.inView && dial.visible && !!dial.Window.window?.visible
                triggeredOnStart: true
                interval: dial.seconds ? 1000 : 60000
                onTriggered: {
                    dial.now = new Date();
                    const unit = dial.seconds ? 1000 : 60000;
                    interval = unit - dial.now.getTime() % unit;
                }
            }
            Column {
                id: digits
                anchors.centerIn: parent
                width: Math.max(0, parent.width - Theme.spaceM * 2)
                spacing: Theme.spaceXs
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 34
                    font.weight: Font.DemiBold
                    minimumPixelSize: 16
                    fontSizeMode: Text.HorizontalFit
                    text: Qt.formatTime(dial.now,(dial.format?.hour12 ? "h:mm" : "hh:mm")
                        + (dial.seconds ? ":ss" : "") + (dial.format?.hour12 ? " AP" : ""))
                }
                Text {
                    visible: root.card.dateFormat !== false
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                    text: Qt.formatDate(dial.now,Qt.locale(),Locale.LongFormat)
                }
            }
        }
    }
    Component {
        id: catalogueRows
        CommunityEntities {
            source: root.presentation
            board: root.board
            installationId: root.installationId
            live: root.live && root.inView
            reviewRequired: root.reviewRequired
            viewport: root.viewport
            originX: root.originX + body.x
            originY: root.originY + body.y
            depth: root.depth
            onNavigate: path => root.navigate(path)
        }
    }
    Component {
        id: container
        LayoutGroup {
            mode: root.mode
            source: root.presentation
            path: root.path
            navigationPath: root.switched ? root.navigationPath.concat("states", root.stateChoice) : root.navigationPath
            board: root.board
            installationId: root.installationId
            // A nested predicate determines the scroll extent even off screen.
            // Individual leaves below it still release their live data.
            live: root.live && root.matches
            reviewRequired: root.reviewRequired
            viewport: root.viewport
            originX: root.originX + body.x
            originY: root.originY + body.y
            depth: root.depth
            onNavigate: path => root.navigate(path)
            onEditCard: path => root.editCard(path)
        }
    }
    Component {
        id: leaf
        LovelaceLeaf {
            card: root.presentation
            board: root.board
            installationId: root.installationId
            live: root.live && root.inView
            // Prepare first-screen control shells as well as charts. Hidden
            // shells have no live data or action grants. Cameras stay demand-only.
            prepareInline: (mode === "details/HistoryTile.qml" || mode === "auto") && !!root.viewport?.prepareControls
                && root.originY < root.viewport.screenHeight
            reviewRequired: root.reviewRequired
            onNavigate: path => root.navigate(path)
        }
    }

    Loader {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spaceXs
        active: root.editing && root.path[0] === "views" && !root.section
        visible: active
        anchors.rightMargin: Theme.spaceXs + (["grid", "horizontal-stack", "vertical-stack"].includes(root.mode)
            && !root.title ? Theme.controlHeight : 0)
        sourceComponent: ActionButton {
            compact: true
            glyph: "mdi:pencil-outline"
            ToolTip.text: qsTr("Edit card YAML")
            Accessible.name: ToolTip.text
            onClicked: root.editCard(root.path)
        }
    }
}

