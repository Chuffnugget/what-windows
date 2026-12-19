pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import "../controls"
import "../widgets/homeassistant"
import "LovelaceLayout.js" as Engine

Item {
    id: root
    required property var card
    required property var board
    required property string installationId
    required property bool live
    property bool reviewRequired: false
    property var path: []
    property bool section: false
    property int depth: 0
    property var viewport: null
    property real originY: 0
    signal navigate(string path)
    signal editCard(var path)

    readonly property string mode: Engine.container(card, section)
    readonly property bool editing: !!board?.editing
    readonly property bool inView: !viewport || (originY < viewport.contentY + viewport.height
        && originY + Math.max(1, height) > viewport.contentY)
    readonly property var conditions: {
        const rules = card.visibility === undefined ? [] :
            card.visibility instanceof Array ? Array.from(card.visibility) : [null];
        if (mode === "conditional")
            rules.push(...(card.conditions instanceof Array ? Array.from(card.conditions) : [null]));
        return rules;
    }
    readonly property var dependencies: Engine.conditionEntities(conditions)
    readonly property bool retainOffscreen: !!body.item?.retainOffscreen
    readonly property bool capacityMiss: {
        for (let i = 0; i < subscriptions.count; ++i)
            if ((subscriptions.itemAt(i) as EntitySubscription)?.limitReached) return true;
        return false;
    }
    readonly property bool matches: {
        if (!conditions.length) return true;
        const states = new Map();
        for (let i = 0; i < subscriptions.count; ++i) {
            const watcher = subscriptions.itemAt(i) as EntitySubscription;
            if (watcher && (watcher.online || watcher.row.local) && watcher.row.entity_id)
                states.set(watcher.binding.entityId, watcher.row);
        }
        return conditions.every(condition => Engine.testCondition(condition, states,
            viewport?.width ?? width, viewport?.height ?? height) === true);
    }
    readonly property bool grouped: ["entities", "glance", "graphs", "picture"].includes(mode)
    readonly property int inset: grouped ? Theme.spaceS : 0
    readonly property string title: mode === "heading-badges" ? ""
        : mode && card.type === "entity-filter" && typeof card.card?.title === "string"
        ? card.card.title : mode && typeof card.title === "string" ? card.title : ""
    readonly property bool hideEmpty: card.type === "entity-filter" && card.show_empty === false
        && body.item?.implicitHeight === 0 && !editing

    // A collapsed stack hides its children until they report a height.
    readonly property real noticeHeight: capacityMiss ? statusLine.implicitHeight + Theme.spaceS : 0
    implicitHeight: noticeHeight + (body.active && !hideEmpty ? (body.item?.implicitHeight ?? 0) + heading.height + inset * 2 : 0)
    visible: matches || editing || capacityMiss

    Repeater {
        id: subscriptions
        model: root.live && !root.editing ? root.dependencies : []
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
        border.color: Theme.separator
        radius: Theme.cornerRadius * 2
    }
    Text {
        id: statusLine
        width: root.width
        visible: root.capacityMiss
        wrapMode: Text.Wrap
        font.family: Theme.fontFamily
        color: Theme.warning
        text: qsTr("Waiting for capacity to check visibility.")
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
        x: root.inset
        y: root.inset + heading.height + root.noticeHeight
        width: Math.max(0, root.width - root.inset * 2)
        height: Math.max(0, root.height - y - root.inset)
        active: root.matches || root.editing
        sourceComponent: root.depth > 32 ? nestedLimit : root.mode ? container : leaf
    }
    Component {
        id: nestedLimit
        PanelLabel { text: qsTr("This card is nested too deeply."); color: Theme.warning }
    }
    Component {
        id: container
        LayoutGroup {
            mode: root.mode
            source: root.card
            path: root.path
            board: root.board
            installationId: root.installationId
            // A nested predicate determines the scroll extent even off screen.
            // Individual leaves below it still release their live data.
            live: root.live
            reviewRequired: root.reviewRequired
            viewport: root.viewport
            originY: root.originY + body.y
            depth: root.depth
            onNavigate: path => root.navigate(path)
            onEditCard: path => root.editCard(path)
        }
    }
    Component {
        id: leaf
        LovelaceLeaf {
            card: root.card
            board: root.board
            installationId: root.installationId
            live: root.live && root.inView
            reviewRequired: root.reviewRequired
            onNavigate: path => root.navigate(path)
        }
    }

    ActionButton {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spaceXs
        visible: root.editing && root.path[0] === "views" && !root.section
        anchors.rightMargin: Theme.spaceXs + (["grid", "horizontal-stack", "vertical-stack"].includes(root.mode)
            && !root.title ? Theme.controlHeight : 0)
        compact: true
        glyph: "mdi:pencil-outline"
        ToolTip.text: qsTr("Edit card YAML")
        Accessible.name: ToolTip.text
        onClicked: root.editCard(root.path)
    }
}

