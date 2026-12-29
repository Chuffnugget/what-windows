// qml/WidgetCard.qml
import QtQuick
import QtQuick.Controls.Basic
import "contexts"
import "controls"

Item {
    id: card
    clip: false
    property bool selected: false
    property bool editable: false
    property bool placementConfirmed: false
    property bool compactNavigation: false
    property bool autoWidth: false
    property bool iconOnly: false
    property string shortcutLabel: title
    Behavior on width {
        enabled: Theme.menuAnimations && card.autoWidth && card._spawnStarted && !card.exitRequested
        NumberAnimation { duration: 220; easing.type: Easing.InOutCubic }
    }
    signal activated
    activeFocusOnTab: compactNavigation
    Accessible.role: compactNavigation ? Accessible.Button : Accessible.Pane
    Accessible.name: compactNavigation ? shortcutLabel : [title, sourceLabel].filter(Boolean).join(" · ")
    readonly property string fullLabel: [title, sourceLabel, homeLabel !== sourceLabel ? homeLabel : ""].filter(Boolean).join(" · ")
    ToolTip.text: shortcutLabel
    ToolTip.visible: iconOnly && hovered && !dragHandler.active
    ToolTip.delay: Theme.toolTipDelay
    Keys.onReturnPressed: event => {
        if (compactNavigation)
            activated();
        else
            event.accepted = false;
    }
    Keys.onSpacePressed: event => {
        if (compactNavigation)
            activated();
        else
            event.accepted = false;
    }
    signal selectedRequested
    signal inspectRequested
    signal liveMoved(real nx, real ny)
    signal dragStarted
    signal dragEnded
    signal interactionStarted
    signal interactionEnded
    signal expanding
    signal expansionFinished
    property WidgetBoard viewport: null
    property bool interactionCancelled: false
    readonly property bool interacting: (dragHandler.active || resizeHandler.active) && !interactionCancelled
    readonly property bool resizing: resizeHandler.active
    property point interactionPointer: Qt.point(0, 0)
    property point startWorld: Qt.point(0, 0)
    property rect startBounds: Qt.rect(0, 0, 0, 0)

    function boardPoint(position) {
        return viewport ? viewport.mapFromItem(null, position.x, position.y) : position;
    }

    function worldPoint(point) {
        return Qt.point((point.x + (viewport ? viewport.offsetX : 0)) / viewZoom,
                        (point.y + (viewport ? viewport.offsetY : 0)) / viewZoom);
    }

    function beginInteraction(handler) {
        interactionCancelled = false;
        startWorld = worldPoint(boardPoint(handler.centroid.scenePressPosition));
        startBounds = Qt.rect(x, y, width, height);
        // The derived interacting binding can still be false during activeChanged.
        // Use the handler that woke us before the board starts its first pan frame.
        updateInteraction(handler);
        interactionStarted();
    }

    // Keep the original grab in world coordinates. Panning or zooming can
    // change the transform between the press and the next pointer event.
    function updateInteraction(handler) {
        const source = handler || (resizeHandler.active ? resizeHandler : dragHandler);
        if (interactionCancelled || !source.active || source.centroid.id < 0)
            return;
        interactionPointer = boardPoint(source.centroid.scenePosition);
        const current = worldPoint(interactionPointer);
        const dx = current.x - startWorld.x;
        const dy = current.y - startWorld.y;
        if (source === resizeHandler) {
            width = Math.max(240, Math.min(1200, startBounds.width + dx));
            height = Math.max(minExpandedHeight, Math.min(1600, startBounds.height + dy));
        } else {
            x = startBounds.x + dx;
            y = startBounds.y + dy;
        }
    }
    property bool inViewport: true
    visible: inViewport

    // IMPORTANT: string to avoid 32-bit overflow + keep per-widget settings stable
    property string modelId: ""

    property string title: "Widget"
    property string caption: ""
    property string homeLabel: ""
    property string sourceLabel: homeLabel
    property bool showSource: !!sourceLabel
    property int sourceIndex: 0
    property string iconName: ""
    property color iconColor: accent

    // Link-picking overlay support (set by WidgetBoard delegate)
    property bool pickMode: false
    property var pickBoard: null
    property string pickIdKey: ""
    property bool _pickHover: false


    // Spawn animation (staggered startup)
    property bool animateIn: false
    property int spawnDelayMs: 0
    property int spawnDurationMs: 220

    // Exit animation (app close / profile swap)
    property bool exitRequested: false
    property int exitDelayMs: 0
    property int exitDurationMs: 180

    signal moved(real nx, real ny)
    signal resized(real nw, real nh)
    signal closeRequested
    signal exitFinished

    default property alias content: contentHost.data

    property bool collapsed: false
    property real expandedHeight: 260
    property bool initiallyCollapsed: false
    property real initialExpandedHeight: 0
    property bool stateReady: false

    // ---- Metrics ----
    readonly property real dpr: card.Window.window ? card.Window.window.devicePixelRatio : 1.0
    readonly property real px1: 1.0 / dpr
    property real viewZoom: 1.0
    readonly property real outlineWidth: px1 / Math.max(0.001, viewZoom * scale)

    property real cornerRadius: Theme.cardRadius
    property int headerHeight: compactNavigation ? 0 : Theme.cardHeader
    property int minimumCardHeight: 180
    readonly property real minExpandedHeight: compactNavigation ? 44 : Math.min(minimumCardHeight, headerHeight + 140)

    // ---- WHAT surfaces ----
    property color bodyColor: Theme.surface
    property color headerTop: Theme.expandedHeader
    property color headerBottom: Theme.expandedHeader
    property color textColor: Theme.ink
    property color accent: Theme.accent

    property color borderBase: editable ? Theme.outlineStrong : Theme.cardEdge
    property color borderHover: Theme.outline
    property color borderActive: accent
    property color borderPick: Theme.accent

    HoverHandler {
        id: hoverAll
        enabled: !card.pickMode
    }
    property bool hovered: hoverAll.hovered
    property bool activeChrome: card.selected || card.activeFocus || dragHandler.active || widgetContext.visible

    // Window-space host for menus/popups
    readonly property Item menuHost: card.Window.window ? card.Window.window.contentItem : null

    // ---- Context menu ----
    WidgetContext {
        id: widgetContext
        cardItem: card
        onInspectRequested: card.inspectRequested()
        onRemoveRequested: card.closeRequested()
    }

    function reportDragPosition() {
        if (dragHandler.active)
            liveMoved(x, y);
    }
    onXChanged: if (dragHandler.active)
        Qt.callLater(reportDragPosition)
    onYChanged: if (dragHandler.active)
        Qt.callLater(reportDragPosition)
    function applyExpandedHeight(value) {
        collapseAnim.stop();
        expandedHeight = Math.max(value, minExpandedHeight);
        height = compactNavigation ? 44 : collapsed ? headerHeight : expandedHeight;
    }

    // ---- Collapse / expand ----
    NumberAnimation {
        id: collapseAnim
        target: card
        property: "height"
        duration: 160
        easing.type: Easing.OutCubic
        onFinished: if (!card.collapsed) card.expansionFinished()
    }

    function _applyCollapsedState(animated) {
        const targetH = compactNavigation ? 44 : card.collapsed ? card.headerHeight : Math.max(card.expandedHeight, card.minExpandedHeight);

        if (animated && Theme.menuAnimations) {
            collapseAnim.stop();
            collapseAnim.to = targetH;
            collapseAnim.restart();
        } else {
            collapseAnim.stop();
            card.height = targetH;
            if (animated && card.stateReady && !card.collapsed) {
                card.expanding();
                card.expansionFinished();
            }
        }
    }

    function toggleCollapsed() {
        if (compactNavigation)
            return;
        if (!collapsed && !collapseAnim.running)
            expandedHeight = Math.max(height, minExpandedHeight);
        collapsed = !collapsed;
    }

    onCollapsedChanged: _applyCollapsedState(true)

    onHeightChanged: {
        if (!card.collapsed && collapseAnim.running)
            card.expanding();
        if (!card.collapsed && !resizeHandler.active && !card.exitRequested && !collapseAnim.running) {
            card.expandedHeight = Math.max(card.height, card.minExpandedHeight);
        }
    }

    Rectangle {
        anchors.fill: parent
        color: card.compactNavigation && (card.hovered || card.activeChrome) ? Theme.wash(card.iconColor) : card.bodyColor
        radius: card.cornerRadius

        // Select on bare space behind the controls. Do not pass the click to
        // a covered title bar on another card.
        TapHandler {
            acceptedButtons: Qt.LeftButton
            enabled: !card.pickMode && !card.exitRequested
            gesturePolicy: TapHandler.WithinBounds
            onTapped: card.selectedRequested()
        }
    }
    Rectangle {
        id: outline
        objectName: "cardOutline"
        anchors.fill: parent
        z: 80
        radius: card.cornerRadius
        color: "transparent"
        // Preserve a screen-pixel stroke through fractional board transforms.
        antialiasing: true
        border.pixelAligned: false
        border.width: card.outlineWidth * (card.activeChrome && card.editable ? Theme.focusStroke : 1)
        border.color: card.pickMode ? (card._pickHover ? Theme.accentHover : card.borderPick) : card.placementConfirmed ? Theme.placement : card.activeChrome ? card.borderActive : card.hovered ? card.borderHover : card.borderBase
        Behavior on border.color {
            enabled: Theme.menuAnimations
            ColorAnimation {
                duration: 140
            }
        }
        Accessible.ignored: true
    }

    // ---- Header + content ----
    Item {
        id: clipper
        anchors.fill: parent
        clip: true
        z: 5

        Rectangle {
            id: header
            objectName: "cardHeader"
            visible: !card.compactNavigation
            x: 0
            y: 0
            width: parent.width
            height: card.headerHeight
            radius: card.cornerRadius
            antialiasing: true
            z: 10

            color: card.editable ? Theme.editSurface : card.selected ? Theme.selected : Theme.surface

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: card.cornerRadius
                color: header.color
                visible: !card.collapsed
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: card.px1
                color: Theme.separator
                opacity: card.editable && !card.collapsed ? 1 : 0
                Behavior on opacity {
                    enabled: Theme.menuAnimations
                    NumberAnimation {
                        duration: 120
                    }
                }
            }
        }

        Glyph {
            id: headerIcon
            objectName: "widgetHeaderIcon"
            visible: !card.compactNavigation && card.iconName.length > 0
            name: card.iconName
            ink: card.iconColor
            width: Theme.cardGlyph
            height: width
            anchors.left: parent.left
            anchors.leftMargin: Theme.cardInset
            anchors.verticalCenter: header.verticalCenter
            z: 12
        }
        Text {
            font.family: Theme.fontFamily
            id: titleText
            visible: !card.compactNavigation
            text: card.title
            textFormat: Text.PlainText
            color: card.textColor
            font.pixelSize: Math.min(Theme.fontCard, 18)
            font.weight: Font.DemiBold
            objectName: "widgetTitle"
            elide: Text.ElideRight
            anchors.left: parent.left
            anchors.leftMargin: headerIcon.visible ? Theme.cardInset + Theme.cardGlyph + Theme.spaceS : Theme.cardInset
            anchors.right: parent.right
            anchors.rightMargin: (parent.width - menuBtn.x) + Theme.spaceXs + (headerHome.visible ? headerHome.width + Theme.spaceS : 0)
            anchors.verticalCenter: header.verticalCenter
            z: 12
        }

        Text {
            id: headerHome
            objectName: "widgetSource"
            visible: card.showSource && !!text && !card.compactNavigation
            text: Theme.homeTag(card.sourceLabel, card.sourceIndex)
            textFormat: Text.PlainText
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            width: Math.min(implicitWidth, card.width * 0.34)
            elide: Text.ElideRight
            anchors.right: parent.right
            anchors.rightMargin: parent.width - menuBtn.x + Theme.spaceXs
            anchors.verticalCenter: header.verticalCenter
            z: 12
        }

        Text {
            id: captionLabel
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: card.headerHeight + Theme.spaceS
            anchors.leftMargin: Theme.spaceM
            anchors.rightMargin: Theme.spaceM
            visible: !card.compactNavigation && !card.collapsed && !!card.caption
            text: card.caption
            textFormat: Text.PlainText
            color: Theme.secondary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            elide: Text.ElideRight
        }
        Item {
            id: contentHost
            objectName: "cardContentHost"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: card.compactNavigation ? 0 : card.headerHeight + Theme.spaceXs
                + (card.caption ? captionLabel.implicitHeight + Theme.spaceXs : 0)
            anchors.leftMargin: 12
            anchors.rightMargin: card.compactNavigation && !card.iconOnly ? 42 : 12
            // The outer clipper reveals the same layout throughout a fold.
            // Only an actual resize should reflow a chart, document or camera.
            height: card.compactNavigation ? card.height
                : Math.max(0, (card.resizing ? card.height : card.expandedHeight) - y - Theme.cardBottom)
            clip: true
            z: 5
            visible: card.compactNavigation || !card.collapsed
        }
    }

    // ---- Menu button ----
    QuietButton {
        id: menuBtn
        objectName: "cardMenuButton"
        width: Theme.compactHeight
        height: Theme.compactHeight
        x: card.width - width - Theme.spaceS
        y: ((card.compactNavigation ? card.height : card.headerHeight) - height) / 2
        z: 20
        compact: true
        glyph: "more"
        opacity: card.iconOnly ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { enabled: Theme.menuAnimations; NumberAnimation { duration: 120 } }
        enabled: !card.exitRequested && !card.pickMode && !card.iconOnly
        Accessible.name: qsTr("Widget menu · %1").arg(card.fullLabel)
        ToolTip.text: Accessible.name
        onClicked: widgetContext.openAbove(menuBtn, card.menuHost)
    }

    // ---- Title bar: toggle, move and open the menu ----
    Item {
        id: dragZone
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: card.compactNavigation ? card.height : header.height
        z: 15 // Under the menu button, including when the board is zoomed.

        property bool hintDismissed: false
        HoverHandler {
            id: titleHover
            cursorShape: card.editable ? Qt.OpenHandCursor : Qt.PointingHandCursor
            onHoveredChanged: if (!hovered) dragZone.hintDismissed = false
        }
        ToolTip.visible: titleHover.hovered && !dragZone.hintDismissed && !dragHandler.active && !card.compactNavigation
                         && (titleText.truncated || (!!card.sourceLabel && (!headerHome.visible || headerHome.truncated))
                             || (!!card.homeLabel && card.homeLabel !== card.sourceLabel))
        ToolTip.text: card.fullLabel
        ToolTip.delay: Theme.toolTipDelay
        TapHandler {
            acceptedButtons: Qt.LeftButton
            acceptedModifiers: Qt.NoModifier
            // Grab just the top title bar. A passive tap would also toggle
            // every card behind it. DragHandler can still take over to move.
            gesturePolicy: TapHandler.WithinBounds
            enabled: !card.exitRequested && !card.pickMode
            onPressedChanged: if (pressed) dragZone.hintDismissed = true
            onTapped: point => {
                const start = point.scenePressPosition;
                const end = point.scenePosition;
                if (Math.hypot(end.x - start.x, end.y - start.y) > dragThreshold)
                    return;
                card.forceActiveFocus();
                card.selectedRequested();
                if (card.compactNavigation)
                    card.activated();
                else
                    card.toggleCollapsed();
            }
        }

        DragHandler {
            id: dragHandler
            acceptedModifiers: card.viewport && card.viewport.editModifier ? Qt.ControlModifier : Qt.NoModifier
            target: null
            enabled: card.editable && !card.exitRequested && !card.pickMode
            acceptedButtons: Qt.LeftButton
            cursorShape: dragHandler.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            onActiveChanged: {
                if (active) {
                    card.selectedRequested();
                    card.dragStarted();
                    card.beginInteraction(dragHandler);
                } else {
                    card.moved(card.x, card.y);
                    card.dragEnded();
                    card.interactionEnded();
                }
            }
            onCentroidChanged: card.updateInteraction(dragHandler)
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.RightButton
            preventStealing: true
            enabled: !card.exitRequested && !card.pickMode
            onPressed: function (m) {
                m.accepted = true;
                dragZone.hintDismissed = true;
                Qt.callLater(function () {
                    widgetContext.openAbove(header, card.menuHost);
                });
            }
        }
    }

    // ---- RESIZE ----
    Item {
        id: grip
        anchors.rightMargin: 8
        objectName: "resizeHandle"
        width: Theme.resizeGrip
        height: Theme.resizeGrip
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        z: 50
        visible: card.editable && !card.compactNavigation && !card.exitRequested && !card.collapsed && !card.pickMode && (card.hovered || card.selected || resizeHandler.active)
        ToolTip.visible: gripHover.hovered && !resizeHandler.active
        ToolTip.delay: Theme.toolTipDelay
        ToolTip.text: qsTr("Drag to resize")

        HoverHandler {
            id: gripHover
            cursorShape: Qt.SizeFDiagCursor
        }
        Glyph {
            objectName: "resizeGlyph"
            name: "resize"
            strokeWidth: 3
            width: 8
            height: 8
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 5
            anchors.bottomMargin: 3
            fillColor: gripHover.hovered || resizeHandler.active ? Theme.accent : Theme.surface
            ink: gripHover.hovered || resizeHandler.active ? Theme.accent : Theme.secondary
            Accessible.ignored: true
        }

        DragHandler {
            id: resizeHandler
            target: null
            enabled: card.editable && !card.exitRequested && !card.collapsed && !card.pickMode
            acceptedButtons: Qt.LeftButton
            cursorShape: Qt.SizeFDiagCursor

            onActiveChanged: {
                if (active) {
                    collapseAnim.stop();
                    card.beginInteraction(resizeHandler);
                } else {
                    card.resized(card.width, card.height);
                    card.interactionEnded();
                }
            }
            onCentroidChanged: card.updateInteraction(resizeHandler)
        }
    }

    // ---- LINK PICK OVERLAY ----
    MouseArea {
        id: pickOverlay
        anchors.fill: parent
        z: 999999
        visible: card.pickMode && !card.exitRequested
        enabled: visible
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor

        onEntered: card._pickHover = true
        onExited: card._pickHover = false

        // Keep the overlay in place through release. Disabling it on press
        // lets the same click reach the newly enabled title or body.
        onClicked: function (mouse) {
            if (mouse.button === Qt.RightButton) {
                if (card.pickBoard && card.pickBoard.cancelLinkPick)
                    card.pickBoard.cancelLinkPick();
                return;
            }

            if (card.pickBoard && card.pickBoard.pickLinkTarget)
                card.pickBoard.pickLinkTarget(card.pickIdKey);
        }
    }

    // ---- spawn / exit animations ----
    property bool _spawnStarted: false
    property bool _exitStarted: false

    function _startSpawnIfNeeded() {
        if (_spawnStarted || !animateIn)
            return;
        _spawnStarted = true;
        card.opacity = 0.0;
        card.scale = 0.98;

        spawnAnim.restart();
    }

    function _startExitIfNeeded() {
        if (_exitStarted || !exitRequested)
            return;
        _exitStarted = true;
        spawnAnim.stop();
        if (!Theme.menuAnimations || !visible) {
            opacity = 0;
            Qt.callLater(card.exitFinished);
            return;
        }
        exitAnim.restart();
    }

    Component.onCompleted: {
        collapsed = !compactNavigation && initiallyCollapsed;
        expandedHeight = Math.max(initialExpandedHeight || height, minExpandedHeight);
        _applyCollapsedState(false);
        stateReady = true;
        _startSpawnIfNeeded();
    }

    onAnimateInChanged: if (animateIn)
        _startSpawnIfNeeded()
    onExitRequestedChanged: if (exitRequested) {
        widgetContext.close();
        _startExitIfNeeded()
    }

    SequentialAnimation {
        id: spawnAnim
        PauseAnimation {
            duration: Math.max(0, card.spawnDelayMs)
        }
        ParallelAnimation {
            NumberAnimation {
                target: card
                property: "opacity"
                to: 1.0
                duration: Math.max(1, card.spawnDurationMs)
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: card
                property: "scale"
                to: 1.0
                duration: Math.max(1, card.spawnDurationMs)
                easing.type: Easing.OutCubic
            }
        }
    }

    SequentialAnimation {
        id: exitAnim
        PauseAnimation {
            duration: Math.max(0, card.exitDelayMs)
        }
        ParallelAnimation {
            NumberAnimation {
                target: card
                property: "opacity"
                to: 0.0
                duration: Math.max(1, card.exitDurationMs)
                easing.type: Easing.InOutCubic
            }
            NumberAnimation {
                target: card
                property: "scale"
                to: 0.98
                duration: Math.max(1, card.exitDurationMs)
                easing.type: Easing.InOutCubic
            }
        }
        ScriptAction {
            script: {
                card.visible = false;
                card.exitFinished();
            }
        }
    }
}
