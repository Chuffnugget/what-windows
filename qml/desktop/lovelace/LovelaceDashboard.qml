pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "LovelaceLayout.js" as Engine
import "Editor.js" as Editor
import "Community.js" as Community

Item {
    id: dashboard
    objectName: "lovelaceDashboard"
    required property var document
    property var expandedViews: null
    required property var board
    required property string installationId
    required property bool live
    property bool reviewRequired: false
    property string dashboardPath: ""
    property int viewIndex: 0
    signal editCard(var path)

    readonly property var homes: board?.homes || []
    readonly property int homeIndex: installationId ? homes.findIndex(site => site.id === installationId) : -1
    readonly property var views: expandedViews ? Engine.array(expandedViews)
        : (document?.decluttering_templates || document?.streamline_templates)
        && typeof backendManager !== "undefined" ? Engine.array(backendManager.lovelaceViews(document))
                                                 : Engine.array(document?.views)
    readonly property var view: permitted(viewIndex) &&
        (linkedPath === null ? tabVisible(viewIndex) : linkedPath === viewPath(viewIndex)) ? views[viewIndex] : null
    readonly property var path: ["views", viewIndex]
    readonly property string mode: {
        if (view?.panel === true) return "panel";
        if (view?.type) return Community.layout(view.type) || String(view.type);
        return view?.sections?.length ? "sections" : "masonry";
    }
    readonly property bool sections: mode === "sections" && !!view?.sections?.length
    readonly property bool supported: ["masonry", "sidebar", "panel", "sections", "horizontal-layout", "vertical-layout", "grid-layout"].includes(mode)
    readonly property bool subview: view?.subview === true
    readonly property string basePath: Editor.dashboardPath(dashboardPath, document)
    property var history: []
    property var linkedPath: null
    property string navigationError: ""

    function permitted(index) {
        const candidate = views[index];
        // A hidden tab is still linkable. An HA user allowlist cannot be
        // evaluated using a PC's identity and must remain closed.
        return !!candidate && (candidate.visible === undefined || typeof candidate.visible === "boolean");
    }
    function tabVisible(index) {
        return permitted(index) && !views[index].subview && views[index].visible !== false;
    }
    function firstTab() {
        return views.findIndex((candidate, i) => tabVisible(i));
    }
    // Use Lovelace routes for history. Editing YAML can delete or reorder a
    // view while its former position still points to an unrelated subview.
    function viewPath(index) {
        return String(views[index]?.path ?? index);
    }
    function findPath(slug) {
        return views.findIndex((candidate, i) => permitted(i) && viewPath(i) === slug);
    }
    function syncView() {
        if (!view && linkedPath !== null) {
            const moved = findPath(linkedPath);
            if (moved >= 0) viewIndex = moved;
        }
        if (!view) {
            linkedPath = null;
            history = [];
            viewIndex = views.length ? firstTab() : 0;
        }
        revealTab();
    }
    function revealTab() {
        const tab = tabs.itemAt(viewIndex);
        if (!tab || !tab.visible) return;
        if (tab.x < strip.contentX) strip.contentX = tab.x;
        else if (tab.x + tab.width > strip.contentX + strip.width)
            strip.contentX = Math.max(0, tab.x + tab.width - strip.width);
    }
    function select(index, returning = false) {
        if (!permitted(index)) return false;
        if (tabVisible(index)) history = [];
        else if (!returning && view && index !== viewIndex)
            history = history.slice(-127).concat(viewPath(viewIndex));
        navigationError = "";
        linkedPath = viewPath(index);
        viewIndex = index;
        return true;
    }
    function destination(path) {
        if (typeof path !== "string" || !path || /^(?:[a-z]+:|\/\/)/i.test(path)) return -1;
        const local = path.split(/[?#]/)[0].replace(/\/$/, "");
        const prefix = "/" + basePath;
        let slug = local;
        if (basePath && local === prefix) return firstTab();
        if (basePath && local.startsWith(prefix + "/")) slug = local.slice(prefix.length + 1);
        else if (basePath && local.startsWith(basePath + "/")) slug = local.slice(basePath.length + 1);
        else if (local.startsWith("./")) slug = local.slice(2);
        if (!slug || slug.includes("/") || slug.includes("\\") || slug === "." || slug === "..") return -1;
        return findPath(slug);
    }
    function navigate(path) {
        if (select(destination(path))) return true;
        navigationError = qsTr("This link has no matching view in the imported dashboard.");
        return false;
    }
    function back() {
        const explicit = destination(view?.back_path);
        if (explicit >= 0 && explicit !== viewIndex) {
            history = history.slice(0, Math.max(0, history.lastIndexOf(viewPath(explicit))));
            select(explicit, true);
            return;
        }
        while (history.length) {
            const previous = findPath(history[history.length - 1]);
            history = history.slice(0, -1);
            if (previous !== viewIndex && select(previous, true)) return;
        }
        select(firstTab());
    }

    Component.onCompleted: syncView()
    // Keep queued layout work scoped to this instance. Replacing a live
    // editor preview can destroy it before the next event loop iteration.
    Timer { id: sync; interval: 0; onTriggered: dashboard.syncView() }
    onViewsChanged: sync.restart()
    onViewIndexChanged: {
        if (scroll.contentItem) scroll.contentItem.contentY = 0;
        sync.restart();
    }

    component ViewGroup: LayoutGroup {
        width: content.width
        source: dashboard.view || ({})
        path: dashboard.path
        board: dashboard.board
        installationId: dashboard.installationId
        reviewRequired: dashboard.reviewRequired
        live: dashboard.live
        viewport: scroll.contentItem
        originY: y
        onNavigate: path => dashboard.navigate(path)
        onEditCard: path => dashboard.editCard(path)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spaceL
        spacing: Theme.spaceM

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceS
            ActionButton {
                visible: dashboard.subview || dashboard.view?.visible === false
                glyph: "mdi:arrow-left"
                text: qsTr("Back")
                onClicked: dashboard.back()
            }
            Text {
                Layout.maximumWidth: dashboard.width * 0.35
                text: dashboard.subview ? dashboard.view?.title || qsTr("Subview")
                                        : dashboard.document?.title || ""
                visible: text.length > 0
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontHeading
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
            QuietButton {
                glyph: "mdi:chevron-left"
                visible: strip.contentWidth > strip.width + 1
                enabled: strip.contentX > 0
                Accessible.name: qsTr("Scroll views left")
                onClicked: strip.contentX = Math.max(0, strip.contentX - strip.width * 0.8)
            }
            Flickable {
                id: strip
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: Theme.controlHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick
                contentWidth: tabRow.implicitWidth
                contentHeight: height
                Row {
                    id: tabRow
                    spacing: Theme.spaceXs
                    Repeater {
                        id: tabs
                        model: dashboard.views
                        delegate: ActionButton {
                            required property var modelData
                            required property int index
                            visible: dashboard.tabVisible(index)
                            checked: dashboard.viewIndex === index
                            width: Math.min(220, implicitWidth)
                            text: modelData.title || modelData.path || qsTr("View %1").arg(index + 1)
                            glyph: typeof modelData.icon === "string" && modelData.icon.startsWith("mdi:")
                                ? modelData.icon : ""
                            ToolTip.text: text
                            onClicked: dashboard.select(index)
                        }
                    }
                }
            }
            QuietButton {
                glyph: "mdi:chevron-right"
                visible: strip.contentWidth > strip.width + 1
                enabled: strip.contentX + strip.width < strip.contentWidth
                Accessible.name: qsTr("Scroll views right")
                onClicked: strip.contentX = Math.min(strip.contentWidth - strip.width, strip.contentX + strip.width * 0.8)
            }
            Text {
                objectName: "lovelaceDashboardHome"
                readonly property string home: dashboard.homes[dashboard.homeIndex]?.displayName || qsTr("Unpaired home")
                text: Theme.homeTag(home, dashboard.homeIndex + 1)
                visible: !!dashboard.installationId && (dashboard.homes.length > 1 || dashboard.homeIndex < 0)
                Layout.maximumWidth: dashboard.width * 0.24
                Layout.minimumWidth: Math.min(implicitWidth, 52)
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
                color: Theme.secondary
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Accessible.name: qsTr("Dashboard home · %1").arg(home)
                ToolTip.text: home
                ToolTip.visible: sourceHover.hovered
                ToolTip.delay: Theme.toolTipDelay
                HoverHandler { id: sourceHover }
            }
        }
        Text {
            Layout.fillWidth: true
            text: dashboard.navigationError || (!dashboard.view ? qsTr("No visible views. Edit the dashboard YAML to add a view or change its visibility.")
                : !dashboard.supported ? qsTr("Unsupported view layout. Showing its cards in columns.")
                : !dashboard.sections && !dashboard.view.cards?.length && !dashboard.view.badges?.length
                    && !dashboard.view.header?.card && !dashboard.view.footer?.card
                    ? qsTr("This view is empty. Add a card or edit the dashboard YAML.") : "")
            visible: !!text
            textFormat: Text.PlainText
            color: Theme.warning
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
        }
        WidgetScroll {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            reserveResizeHandle: false
            contentHeight: content.implicitHeight + Theme.spaceL
            Column {
                id: content
                width: Math.max(0, scroll.availableWidth - Theme.spaceM)
                spacing: Theme.spaceL
                ViewGroup { mode: "header" }
                ViewGroup { mode: "badges" }
                ViewGroup {
                    objectName: "lovelaceViewContent"
                    mode: dashboard.sections ? "sections" :
                        dashboard.supported && dashboard.mode !== "sections" ? dashboard.mode : "masonry"
                }
                ViewGroup { mode: "footer" }
            }
        }
    }
}

