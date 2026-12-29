import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"
import "../widgets/homeassistant/Bindings.js" as EntityBindings

Popup {
    id: root
    objectName: "widgetPicker"
    popupType: Popup.Item
    property var board: null
    readonly property var hostWindow: board ? board.window : null
    parent: hostWindow ? hostWindow.contentItem : null
    width: Math.min(browsing ? 760 : 428, parent ? parent.width - 16 : 428)
    height: Math.min(browsing ? 596 : implicitHeight, parent ? parent.height - 16 : implicitHeight)
    padding: 16
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    property bool glowActive: false
    property real reveal: 0
    property bool travelEnabled: false
    Behavior on x {
        enabled: root.travelEnabled && Theme.menuAnimations
        NumberAnimation { id: travelX; duration: 240; easing.type: Easing.InOutCubic }
    }
    Behavior on y {
        enabled: root.travelEnabled && Theme.menuAnimations
        NumberAnimation { id: travelY; duration: 240; easing.type: Easing.InOutCubic }
    }
    readonly property real slideOffset: placeAtPointer ? 0 : width * (1 - reveal)
    readonly property rect glowRect: {
        const point = board && parent ? board.mapFromItem(parent, x + slideOffset, y) : Qt.point(0, 0);
        return Qt.rect(point.x, point.y, width - slideOffset, height);
    }
    opacity: placeAtPointer ? reveal : 1
    Behavior on reveal {
        NumberAnimation { duration: Theme.menuAnimations ? 260 : 0; easing.type: Easing.InOutCubic }
    }
    enter: Transition { PauseAnimation { duration: Theme.menuAnimations ? 260 : 0 } }
    exit: Transition { PauseAnimation { duration: Theme.menuAnimations ? 260 : 0 } }
    onAboutToShow: {
        if (board) {
            board.closeWidgetContextMenu();
            board.menuGlowIsContext = false;
        }
        clampToWindow();
        glowActive = true;
        reveal = 1;
    }
    onAboutToHide: {
        glowActive = false;
        reveal = 0;
    }
    property bool placeAtPointer: false
    property Item sidebarAnchor: null
    property point spawnPosition: Qt.point(0, 0)
    property point worldPosition: Qt.point(0, 0)
    property bool browsing: false
    property bool chooseWidgetType: false
    property var selectedEntity: null
    property var selectedInstallation: null
    readonly property var catalogue: board ? board.widgetCatalogue.filter(entry => !entry.page) : []
    readonly property var filteredWidgets: {
        const words = widgetList.query.split(/\s+/);
        return catalogue.filter(entry => {
            if (entry.kind === "HaEntity" && !root.selectedEntity && !searchInput.text.trim())
                return false; // Already offered by the primary button.
            if (root.selectedEntity && !EntityBindings.compatible(entry, root.selectedEntity))
                return false;
            const terms = [entry.title, entry.description, entry.pickerCategory, entry.group, entry.kind].join(" ").toLowerCase();
            return words.every(word => terms.includes(word));
        });
    }

    function clampToWindow() {
        if (!parent)
            return;
        const requested = placeAtPointer ? board.mapToItem(parent, spawnPosition.x, spawnPosition.y)
                          : sidebarAnchor ? sidebarAnchor.mapToItem(parent, 0, 0) : Qt.point(parent.width, 16);
        const left = placeAtPointer ? requested.x : board.mapToItem(parent, board.width, 0).x - width;
        x = Math.max(8, Math.min(left, parent.width - width - 8));
        y = Math.max(8, Math.min(requested.y, parent.height - height - 8));
    }

    function popup(boardX, boardY) {
        if (!board || !parent)
            return;
        board.inspectorOpen = false;
        travelEnabled = visible && placeAtPointer;
        placeAtPointer = true;
        spawnPosition = Qt.point(boardX, boardY);
        worldPosition = Qt.point((boardX + board.offsetX) / board.zoom, (boardY + board.offsetY) / board.zoom);
        sidebarAnchor = null;
        browsing = false;
        chooseWidgetType = false;
        selectedEntity = null;
        searchInput.clear();
        clampToWindow();
        open();
        Qt.callLater(clampToWindow);
    }

    function openFrom(anchor) {
        if (!board || !parent)
            return;
        travelEnabled = false;
        placeAtPointer = false;
        sidebarAnchor = anchor || null;
        browsing = false;
        chooseWidgetType = false;
        selectedEntity = null;
        searchInput.clear();
        clampToWindow();
        open();
        Qt.callLater(clampToWindow);
    }

    function activateEntry(entry) {
        if (!entry || !board)
            return;
        if (entry.kind === "HaEntity" && !selectedEntity) {
            startBrowsing(false);
            return;
        }
        addEntry(entry, selectedInstallation, selectedEntity);
    }

    function startBrowsing(customType) {
        chooseWidgetType = customType;
        selectedEntity = null;
        selectedInstallation = null;
        searchInput.clear();
        browsing = true;
    }

    function addEntry(entry, installation, entity) {
        const position = placeAtPointer ? worldPosition : undefined;
        if (entry.kind === "HaLovelace") {
            close();
            board.openLovelace("import");
            return;
        }
        if (entry.kind === "HaEntity" && entity && installation) {
            board.addEntityWidget(installation, entity, position, true, true);
            close();
            return;
        }
        const id = board.addWidget(entry.kind, undefined, undefined, position);
        if (id && entity && installation) {
            const binding = EntityBindings.saved(installation, entity);
            const patch = {display: binding};
            const glyph = board.desktopIconForEntity(entity);
            if (glyph) patch.icon = glyph;
            if (entry.control && entry.kind !== "HaLight") {
                patch.action = binding;
                const actions = EntityBindings.actionsFor(entry, entity);
                if (actions.length === 1) {
                    const field = EntityBindings.actionField(entry.filter, actions[0]);
                    patch.action = Object.assign({}, binding, {service:actions[0].id, variant:EntityBindings.variant(actions[0]), field:field ? field.name : ""});
                }
            }
            board.patchWidgetSettings(id, patch);
            board.updateWidgetTitle(id, entity.name || entity.entity_id, true);
        }
        close();
    }

    onOpened: {
        clampToWindow();
        widgetList.positionViewAtBeginning();
        searchInput.forceActiveFocus();
    }
    onWidthChanged: if (visible)
        clampToWindow()
    onHeightChanged: if (visible)
        clampToWindow()
    onClosed: {
        travelX.stop();
        travelY.stop();
        travelEnabled = false;
        if (board && !board.inspectorOpen)
            board.forceActiveFocus();
    }

    MenuMotion {
        objectName: "menuMotion"
        targetItem: menuContent
        slidingDrawer: !root.placeAtPointer
        reveal: root.reveal
    }
    TapHandler {
        parent: root.parent
        enabled: root.visible && root.board && !root.board.exiting
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => {
            const p = eventPoint.position;
            if (p.x >= root.x && p.x <= root.x + root.width && p.y >= root.y && p.y <= root.y + root.height)
                return;
            const local = root.board.mapFromItem(root.parent, p.x, p.y);
            if (local.x >= 0 && local.y >= 0 && local.x < root.board.width && local.y < root.board.height)
                root.popup(local.x, local.y);
        }
    }
    background: Item {
        clip: true
        Rectangle {
            x: root.slideOffset
            width: parent.width - x
            height: parent.height
            radius: root.placeAtPointer ? Theme.cornerRadius : 0
            color: Theme.surface
            border.color: Theme.accent
        }
    }
    contentItem: Item {
        implicitHeight: menuContent.implicitHeight
        clip: true
        ColumnLayout {
            id: menuContent
            x: root.slideOffset
            width: parent.width
            height: parent.height
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Text {
                    font.family: Theme.fontFamily
                    Layout.fillWidth: true
                    text: root.browsing ? qsTr("Home Assistant entities")
                          : root.selectedEntity ? qsTr("Widgets for %1").arg(root.selectedEntity.name || root.selectedEntity.entity_id)
                                              : qsTr("Add to board")
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: Theme.ink
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                }
                QuietButton {
                    visible: root.browsing || !!root.selectedEntity
                    text: qsTr("All widgets")
                    onClicked: {
                        root.browsing = false;
                        root.selectedEntity = null;
                        searchInput.clear();
                        searchInput.forceActiveFocus();
                    }
                }
                QuietButton {
                    compact: true
                    glyph: "close"
                    Accessible.name: qsTr("Close widget picker")
                    onClicked: root.close()
                }
            }
            ActionButton {
                objectName: "appendLovelaceCard"
                enabled: !root.board?.dashboardLoading
                Layout.fillWidth: true
                visible: !!root.board?.isDashboard && !root.browsing && !root.selectedEntity
                glyph: "dashboard"
                text: qsTr("Add Lovelace card to this view")
                onClicked: {
                    root.close();
                    root.board.openLovelace("append");
                }
            }
            ActionButton {
                objectName: "browseDesktopEntities"
                Layout.fillWidth: true
                visible: !root.browsing
                primary: !root.selectedEntity
                glyph: "home"
                text: root.selectedEntity ? qsTr("Choose another entity") : qsTr("Home Assistant entity")
                onClicked: root.startBrowsing(!!root.selectedEntity)
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: root.browsing && root.visible
                visible: active
                sourceComponent: EntityPicker {
                    bridge: backendManager.homeAssistant
                    onChosen: (installation, row) => {
                        if (!root.chooseWidgetType) {
                            root.addEntry(root.board.definition("HaEntity"), installation, row);
                            return;
                        }
                        root.selectedEntity = row;
                        root.selectedInstallation = installation;
                        root.browsing = false;
                        searchInput.forceActiveFocus();
                    }
                }
            }
            OptionCheckBox {
                objectName: "desktopChooseWidgetType"
                visible: root.browsing
                text: qsTr("Choose a custom widget type")
                checked: root.chooseWidgetType
                onToggled: root.chooseWidgetType = checked
            }
            InputField {
                id: searchInput
                visible: !root.browsing
                objectName: "widgetPickerSearch"
                Layout.fillWidth: true
                placeholderText: root.selectedEntity ? qsTr("Filter compatible widgets…") : qsTr("Find a widget or shortcut…")
                Accessible.name: placeholderText
                Keys.onDownPressed: widgetList.focusFromSearch()
                Keys.onReturnPressed: widgetList.activate(widgetList.defaultIndex())
                Keys.onEnterPressed: widgetList.activate(widgetList.defaultIndex())
                Keys.onEscapePressed: root.close()
            }
            WidgetCategoryList {
                id: widgetList
                visible: !root.browsing
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 0
                Layout.preferredHeight: 320
                entries: root.filteredWidgets
                query: searchInput.text.trim().toLowerCase()
                hasHome: !!root.board && !!root.board.homeMarkerIdKey()
                onEntryChosen: entry => root.activateEntry(entry)
                onSearchFocusRequested: searchInput.forceActiveFocus()
                Keys.onEscapePressed: root.close()
            }
        }
    }
}
