pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import WHAT.Desktop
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
    // The board owns the camera. Only the YAML editor needs an independent scroll view.
    property Item canvasBoard: null
    required property string installationId
    required property bool live
    property bool reviewRequired: false
    property string dashboardPath: ""
    property int viewIndex: 0
    signal editCard(var path)
    signal pageRequested(int index, bool animate)

    readonly property var homes: board?.homes || (typeof backendManager !== "undefined" ? backendManager?.homeAssistant?.installations : null) || []
    readonly property int homeIndex: installationId ? homes.findIndex(site => site.id === installationId) : -1
    readonly property var views: expandedViews ? Engine.array(expandedViews)
        : (document?.decluttering_templates || document?.streamline_templates)
        && typeof backendManager !== "undefined" ? Engine.array(backendManager.lovelaceViews(document))
                                                 : Engine.array(document?.views)
    readonly property var view: permitted(viewIndex) &&
        (linkedPath === null ? tabVisible(viewIndex) : linkedPath === viewPath(viewIndex)) ? views[viewIndex] : null
    readonly property var pageIndexes: {
        const indexes = [];
        for (let i = 0; i < views.length; ++i)
            if (tabVisible(i)) indexes.push(i);
        return indexes;
    }
    readonly property var pageNames: {
        const names = pageIndexes.map(index => pageTitle(index));
        if (names.length === 2 && names[0] !== names[1]) return names;
        return names.map((name, position) => qsTr("%1 · %2").arg(position + 1).arg(name));
    }
    readonly property bool linkedView: !!view && !tabVisible(viewIndex)
    readonly property int currentPage: pageIndexes.indexOf(viewIndex)
    readonly property bool supported: supportsLayout(layoutMode(view))

    function pageTitle(index) {
        const source = views[index];
        return String(source?.title || source?.path || qsTr("View %1").arg(index + 1));
    }
    function layoutMode(source) {
        if (source?.panel === true) return "panel";
        if (source?.type) return Community.layout(source.type) || String(source.type);
        return source?.sections?.length ? "sections" : "masonry";
    }
    function supportsLayout(mode) {
        return ["masonry", "sidebar", "panel", "sections", "horizontal-layout", "vertical-layout", "grid-layout"].includes(mode);
    }
    readonly property string basePath: Editor.dashboardPath(dashboardPath, document)
    property var history: []
    property var linkedPath: null
    property string navigationError: ""

    // Card delegates are rebuilt after a YAML edit. Keep only local navigation
    // choices on this dashboard instance, never in the saved profile.
    readonly property var selectorChoices: new Map()
    function prepareCardEdit(path, nextDocument) {
        if (!selectorChoices.size) return;
        if (!path.length) {
            // The first append to a sections view moves the existing cards
            // into section zero. Their descendants keep the same selection.
            const moved = [];
            for (const [key, choice] of selectorChoices) {
                const location = JSON.parse(key);
                if (location[0] !== "views" || location[2] !== "cards") continue;
                const before = Editor.view(document, location[1]);
                const after = Editor.view(nextDocument, location[1]);
                if (before?.type !== "sections" || before.sections?.length || !after?.sections?.length) continue;
                selectorChoices.delete(key);
                location.splice(2, 0, "sections", 0);
                moved.push([JSON.stringify(location), choice]);
            }
            for (const [key, choice] of moved) selectorChoices.set(key, choice);
            return;
        }
        const parentPath = path.slice(0, -1);
        const index = path[path.length - 1];
        const remaining = Editor.itemAt(nextDocument, parentPath)?.length;
        const removed = Number.isInteger(index) && remaining < Editor.itemAt(document, parentPath)?.length;
        if (removed && parentPath[parentPath.length - 1] === "cards") {
            const key = JSON.stringify(parentPath.slice(0, -1));
            const choice = selectorChoices.get(key);
            if (choice?.mode === "slides") {
                if (!remaining) selectorChoices.delete(key);
                else if (choice.index > index) choice.index--;
                else if (choice.index === index) choice.index = Math.min(index, remaining - 1);
            }
        }
        const shifted = [];
        for (const [key, choice] of selectorChoices) {
            const location = JSON.parse(key);
            if (location.length < path.length || !parentPath.every((part, i) => location[i] === part)) continue;
            const sibling = location[parentPath.length];
            if (sibling === index) {
                selectorChoices.delete(key);
            } else if (removed && Number.isInteger(sibling) && sibling > index) {
                selectorChoices.delete(key);
                location[parentPath.length]--;
                shifted.push([JSON.stringify(location), choice]);
            }
        }
        for (const [key, choice] of shifted) selectorChoices.set(key, choice);
    }

    function permitted(index) {
        const candidate = views[index];
        // A hidden page is still linkable. An HA user allowlist cannot be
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
    }
    function select(index, returning = false, source = viewIndex) {
        if (!permitted(index)) return false;
        if (index !== viewIndex && board?.pageChangeStarted) board.pageChangeStarted();
        const animate = !linkedView && tabVisible(index);
        if (tabVisible(index)) history = [];
        else if (!returning && permitted(source) && index !== source)
            history = history.slice(-127).concat(viewPath(source));
        navigationError = "";
        linkedPath = viewPath(index);
        viewIndex = index;
        if (canvasBoard) pageRequested(index, animate);
        return true;
    }
    function resetPage() {
        if (canvasBoard) pageRequested(viewIndex, false);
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
    function navigate(path, source = viewIndex) {
        if (select(destination(path), false, source)) return true;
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
    onViewIndexChanged: sync.restart()

    component ViewGroup: LayoutGroup {
        required property var page
        width: page.width
        source: page.pageView || ({})
        path: ["views", page.pageIndex]
        board: dashboard.board
        installationId: dashboard.installationId
        reviewRequired: dashboard.reviewRequired
        live: page.pageLive
        viewport: page.viewport
        originY: y
        onNavigate: path => dashboard.navigate(path, page.pageIndex)
        onEditCard: path => dashboard.editCard(path)
    }

    component ViewContent: Column {
        id: content
        required property int pageIndex
        required property int position
        required property bool pageLive
        required property var viewport
        readonly property var pageView: dashboard.tabVisible(pageIndex) ? dashboard.views[pageIndex]
            : pageIndex === dashboard.viewIndex ? dashboard.view : null
        readonly property string layoutMode: dashboard.layoutMode(pageView)
        readonly property bool sections: layoutMode === "sections" && !!pageView?.sections?.length
        readonly property bool supported: dashboard.supportsLayout(layoutMode)
        readonly property bool retaining: header.retainOffscreen || badges.retainOffscreen
            || body.retainOffscreen || footer.retainOffscreen
        spacing: Theme.spaceL
        LovelacePageLinker {
            visible: !!content.pageView
            width: content.width
            page: content.position
            pages: dashboard.pageNames
            title: dashboard.pageTitle(content.pageIndex)
            icon: typeof content.pageView?.icon === "string" ? content.pageView.icon : ""
            dashboardTitle: String(dashboard.document?.title || "")
            home: dashboard.installationId && (dashboard.homes.length > 1 || dashboard.homeIndex < 0)
                ? Theme.homeTag(dashboard.homes[dashboard.homeIndex]?.displayName || qsTr("Unpaired home"), dashboard.homeIndex + 1)
                : ""
            onBack: dashboard.back()
            onJump: position => dashboard.select(dashboard.pageIndexes[position])
        }
        Text {
            width: content.width
            text: !content.pageView ? "" : !content.supported ? qsTr("Unsupported view layout. Showing its cards in columns.")
                : !content.sections && !content.pageView.cards?.length && !content.pageView.badges?.length
                    && !content.pageView.header?.card && !content.pageView.footer?.card
                    ? qsTr("This view is empty. Add a card or edit the dashboard YAML.") : ""
            visible: !!text
            textFormat: Text.PlainText
            color: Theme.warning
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
        }
        ViewGroup { id: header; mode: "header"; page: content }
        ViewGroup { id: badges; mode: "badges"; page: content }
        ViewGroup {
            id: body
            objectName: "lovelaceViewContent"
            page: content
            mode: content.sections ? "sections" :
                content.supported && content.layoutMode !== "sections" ? content.layoutMode : "masonry"
        }
        ViewGroup { id: footer; mode: "footer"; page: content }
    }

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: Theme.spaceL
        spacing: Theme.spaceM

        Text {
            Layout.fillWidth: true
            text: dashboard.navigationError || (!dashboard.view
                ? qsTr("No visible views. Edit the dashboard YAML to add a view or change its visibility.") : "")
            visible: !!text
            textFormat: Text.PlainText
            color: Theme.warning
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
        }
        Loader {
            id: surface
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceComponent: dashboard.canvasBoard ? gridView : preview
            Component {
                id: gridView
                Item {
                    id: frame
                    objectName: "lovelaceGridViewport"
                    clip: true
                    readonly property var camera: dashboard.canvasBoard
                    readonly property real baseZoom: camera ? camera.clamp(camera.defaultZoom, camera.minZoom, camera.maxZoom) : 1
                    readonly property real leftInset: layout.x + surface.x
                    readonly property real topInset: layout.y + surface.y + (dashboard.parent?.y ?? 0)
                    readonly property real gap: Math.max(320, Math.round(width * 0.22))
                    readonly property real stride: width + gap
                    readonly property real viewLeft: world.viewportRect.x
                    readonly property real viewRight: viewLeft + world.viewportRect.width
                    readonly property int nearest: Math.max(0, Math.min(dashboard.pageIndexes.length - 1,
                        Math.floor((viewLeft + (width / world.scale + gap) / 2) / stride)))
                    readonly property bool currentInFull: dashboard.currentPage >= 0
                        && dashboard.currentPage * stride >= viewLeft
                        && dashboard.currentPage * stride + width <= viewRight

                    // Keep the active page under the camera as the window or sidebar resizes.
                    property real previousStride: 0
                    onStrideChanged: {
                        if (previousStride > 0 && camera) {
                            if (camera.navigationRunning) showPage(dashboard.viewIndex, false);
                            else if (dashboard.currentPage > 0)
                                camera.panBy(dashboard.currentPage * (stride - previousStride) * world.scale, 0);
                        }
                        previousStride = stride;
                    }
                    onHeightChanged: if (camera?.navigationRunning) showPage(dashboard.viewIndex, false)
                    Component.onCompleted: previousStride = stride

                    function showPage(index, animate) {
                        if (!camera) return;
                        const page = dashboard.pageIndexes.indexOf(index);
                        const x = Math.max(0, page) * stride;
                        // Do not instantiate every intermediate dashboard on long jumps.
                        if (!animate || camera.zoom !== baseZoom || Math.abs(x - viewLeft) > stride * 1.5) {
                            camera.applyDefaultView(x);
                            return;
                        }
                        // A click can arrive before the neighbour timer has run.
                        // Start its asynchronous load while it is still across the gap.
                        if (world.canPrepare && page >= 0) {
                            if (page === world.visibleRange.x - 1)
                                world.warmRange = Qt.point(page, world.warmRange.y);
                            else if (page === world.visibleRange.y + 1)
                                world.warmRange = Qt.point(world.warmRange.x, page);
                        }
                        camera.centerOnWorldPoint(x + camera.width / (2 * baseZoom),
                            camera.height / (2 * baseZoom), {panDurationMs: 360});
                    }
                    // Following a manual pan must not initiate a second camera move.
                    // Defer until both axes and the zoom anchor have settled for this frame.
                    Timer {
                        id: follow
                        interval: 0
                        onTriggered: {
                            if (dashboard.linkedView || frame.camera?.navigationRunning) return;
                            const index = dashboard.pageIndexes[frame.nearest];
                            if (index === undefined || index === dashboard.viewIndex) return;
                            if (frame.currentInFull) return;
                            dashboard.history = [];
                            dashboard.navigationError = "";
                            dashboard.linkedPath = null;
                            dashboard.viewIndex = index;
                        }
                    }
                    onNearestChanged: follow.restart()
                    onCurrentInFullChanged: if (!currentInFull) follow.restart()
                    Connections {
                        target: dashboard
                        function onPageRequested(index, animate) { frame.showPage(index, animate); }
                    }
                    Connections {
                        target: frame.camera
                        function onNavigationRunningChanged() { follow.restart(); }
                    }
                    Item {
                        id: world
                        objectName: "lovelaceViewGrid"
                        width: frame.width
                        height: childrenRect.height
                        transformOrigin: Item.TopLeft
                        // Use the shader's origin so Ctrl+wheel anchors the pointer
                        // everywhere, including on pages to the right of the first.
                        readonly property rect cameraRect: {
                            const z = frame.camera?.zoom ?? 1;
                            const inset = z / frame.baseZoom - 1;
                            return Qt.rect(((frame.camera?.offsetX ?? 0) - frame.leftInset * inset) / z,
                                           ((frame.camera?.offsetY ?? 0) - frame.topInset * inset) / z,
                                           frame.width / z, frame.height / z);
                        }
                        property rect viewportRect
                        readonly property bool animating: !!frame.camera?.viewAnimating
                        // Apply scale and both offsets once, after the animation step.
                        // Each intermediate transform otherwise traverses every card
                        // and can briefly start and stop the same entity subscriptions.
                        function applyCamera() {
                            const view = cameraRect;
                            scale = frame.camera?.zoom ?? 1;
                            x = -view.x * scale;
                            y = -view.y * scale;
                            viewportRect = view;
                        }
                        onCameraRectChanged: if (!animating) applyCamera()
                        onAnimatingChanged: if (!animating) applyCamera()
                        Connections {
                            target: world.animating ? frame.camera?.window ?? null : null
                            function onAfterAnimating() { world.applyCamera(); }
                        }
                        // Publish both bounds together. On a long jump to the left,
                        // a new start paired with the old end would load every page
                        // between them, even though the camera never went there.
                        readonly property point visibleRange: {
                            const start = viewportRect.x;
                            const end = start + viewportRect.width;
                            return Qt.point(Math.floor((start + frame.gap) / frame.stride),
                                            Math.ceil(end / frame.stride) - 1);
                        }
                        // Prepare just the two neighbours after the viewport settles.
                        // Their feeds and interactions stay dormant until they enter it.
                        property point warmRange: Qt.point(0, -1)
                        readonly property bool canPrepare: visible && !!frame.camera?.window?.visible
                            && frame.camera.window.visibility !== Window.Minimized && !frame.camera.exiting
                        readonly property bool settled: canPrepare && !frame.camera.viewAnimating
                        function scheduleNeighbours() {
                            if (settled && (warmRange.x !== visibleRange.x - 1 || warmRange.y !== visibleRange.y + 1))
                                warmPages.restart();
                            else warmPages.stop();
                        }
                        function rememberVisiblePages() {
                            if (!canPrepare) return;
                            // A user can leave a page before the idle timer fires.
                            // Keep pages already seen within one stride, even on
                            // consecutive gestures. Never bridge a long jump.
                            const first = visibleRange.x;
                            const last = visibleRange.y;
                            const left = warmRange.x < first && warmRange.y >= first - 1;
                            const right = warmRange.y > last && warmRange.x <= last + 1;
                            warmRange = Qt.point(first - (left ? 1 : 0), last + (right ? 1 : 0));
                            scheduleNeighbours();
                        }
                        onVisibleRangeChanged: rememberVisiblePages()
                        onSettledChanged: scheduleNeighbours()
                        onCanPrepareChanged: {
                            if (canPrepare) rememberVisiblePages();
                            else {
                                // A hidden window can stop driving Qt's incubation
                                // controller. Cancel incomplete neighbours before
                                // the QML engine is torn down.
                                warmRange = Qt.point(0, -1);
                            }
                        }
                        Component.onCompleted: {
                            applyCamera();
                            rememberVisiblePages();
                        }
                        Timer {
                            id: warmPages
                            interval: 140
                            onTriggered: world.warmRange = Qt.point(world.visibleRange.x - 1, world.visibleRange.y + 1)
                        }
                        Repeater {
                            model: dashboard.linkedView ? 1 : dashboard.pageIndexes.length
                            delegate: Loader {
                                id: tile
                                required property int index
                                readonly property int viewNumber: dashboard.linkedView ? dashboard.viewIndex
                                    : (dashboard.pageIndexes[index] ?? -1)
                                readonly property bool onScreen: index >= world.visibleRange.x && index <= world.visibleRange.y
                                readonly property bool nearby: index >= world.warmRange.x && index <= world.warmRange.y
                                property bool retaining: false
                                x: index * frame.stride
                                width: frame.width
                                active: viewNumber >= 0 && (onScreen || retaining || nearby)
                                asynchronous: !onScreen
                                // Keep prepared neighbours clipped by the viewport. Rebuilding
                                // their scene graph on the crossing frame stalls the pan.
                                visible: onScreen || retaining || nearby
                                enabled: onScreen || retaining
                                sourceComponent: ViewContent {
                                    objectName: "lovelacePage-" + pageIndex
                                    pageIndex: tile.viewNumber
                                    position: dashboard.linkedView ? -1 : tile.index
                                    pageLive: dashboard.live && tile.onScreen
                                    onRetainingChanged: tile.retaining = retaining
                                    viewport: DesktopPageViewport {
                                        // Visibility is page-local. HA screen rules use window dimensions.
                                        bounds: Qt.rect(
                                            tile.onScreen ? world.viewportRect.x - tile.x : -2 * frame.stride,
                                            tile.onScreen ? world.viewportRect.y : 0,
                                            world.viewportRect.width, world.viewportRect.height)
                                        readonly property real contentX: bounds.x
                                        readonly property real contentY: bounds.y
                                        readonly property real width: bounds.width
                                        readonly property real height: bounds.height
                                        readonly property real screenWidth: frame.width
                                        readonly property real screenHeight: frame.height
                                        readonly property bool prepareControls: (tile.nearby || tile.onScreen) && world.canPrepare
                                            && dashboard.live && !dashboard.reviewRequired
                                        readonly property var selectorChoices: dashboard.selectorChoices
                                        readonly property var tabCache: tabPool
                                        readonly property bool pageVisible: tile.onScreen && world.canPrepare
                                    }
                                }
                            }
                        }
                    }
                    // Dormant items stay outside the camera's transform tree.
                    LovelaceTabCache {
                        id: tabPool
                        idle: world.settled && !frame.camera.editing
                    }
                }
            }
            Component {
                id: preview
                WidgetScroll {
                    id: scroll
                    reserveResizeHandle: false
                    contentHeight: previewCards.implicitHeight + Theme.spaceL
                    readonly property Flickable scroller: contentItem as Flickable
                    Connections {
                        target: dashboard
                        function onViewIndexChanged() {
                            if (scroll.scroller) scroll.scroller.contentY = 0;
                        }
                    }
                    ViewContent {
                        id: previewCards
                        objectName: "lovelaceViewGrid"
                        pageIndex: dashboard.viewIndex
                        position: dashboard.currentPage
                        pageLive: dashboard.live
                        width: Math.max(0, scroll.availableWidth - Theme.spaceM)
                        viewport: QtObject {
                            readonly property real contentX: scroll.scroller?.contentX ?? 0
                            readonly property real contentY: scroll.scroller?.contentY ?? 0
                            readonly property real width: scroll.contentItem?.width ?? 0
                            readonly property real height: scroll.contentItem?.height ?? 0
                            readonly property var selectorChoices: dashboard.selectorChoices
                        }
                    }
                }
            }
        }
    }
}

