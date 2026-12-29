import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../controls"
import "Bindings.js" as Bindings

ColumnLayout {
    id: picker
    objectName: "desktopEntityPicker"
    property var bridge: null
    property var iconLibrary: typeof backendManager !== "undefined" ? backendManager.iconLibrary : null
    property bool showSearchField: true
    property string externalSearch: ""
    readonly property string searchText: showSearchField ? query.text : externalSearch
    property bool liveResults: false
    property string selectedEntityId: ""
    property string resultInstallationId: ""
    property string kind: "all"
    property bool actionTargets: false
    property string initialInstallation: ""
    property string selectedInstallationId: ""
    readonly property string installationId: selectedInstallationId || initialInstallation
                                             || (bridge ? bridge.defaultInstallationId : "")
    readonly property var installations: bridge ? bridge.installations : []
    readonly property var installation: installations.find(entry => entry.id === installationId) || ({})
    readonly property bool online: installation.connected === true && installation.supported === true && installation.enabled !== false
    readonly property bool busy: debounce.running || searchRetry.running || pending.length > 0
    readonly property bool replacing: busy && offset === 0
    property int busyReplies: 0
    readonly property bool more: offset > 0 && offset < total
    readonly property int loaded: rowModel.count
    readonly property var seen: new Set()
    // Only append indexes to the model. Keep complete transport maps (including action
    // arrays) intact, without converting them to ListModel roles or resetting the view.
    ListModel { id: rowModel }
    property var areas: []
    property string areaId: ""
    readonly property var areaChoices: [{id: "", name: qsTr("All areas")}, ...areas]
    property string domain: ""
    property var domains: []
    property string viewMode: ""
    readonly property var domainChoices: [{id: "", name: qsTr("All types")}, ...domains.map(id => ({id: id, name: domainName(id)}))]
    property int offset: 0
    property int total: 0
    property int sharedTotal: -1
    property var rows: []
    property string pending: ""
    property string errorMessage: ""
    property bool completed: false
    signal chosen(var installation, var row)
    signal browseReadingsRequested()
    spacing: Theme.spaceS

    function domainName(id) {
        const words = id.replace(/_/g, " ");
        return words.charAt(0).toUpperCase() + words.slice(1);
    }

    function chooseCurrent() {
        if (online && !replacing && results.currentIndex >= 0 && results.currentIndex < loaded)
            chosen(installation, rows[results.currentIndex]);
    }

    function focusSearch() {
        if (showSearchField && query.enabled)
            query.forceActiveFocus(Qt.TabFocusReason);
        else
            house.forceActiveFocus(Qt.TabFocusReason);
    }

    function cancelPending() {
        searchRetry.stop();
        busyReplies = 0;
        const id = pending;
        pending = "";
        if (id && bridge)
            bridge.cancel(id);
    }

    function queueSearch() {
        if (!completed)
            return;
        cancelPending();
        errorMessage = "";
        if (visible && online)
            debounce.restart();
        else
            debounce.stop();
    }

    function resetResults() {
        rowModel.clear();
        seen.clear();
        rows = [];
        total = 0;
        offset = 0;
    }

    function firstPage(clearRows) {
        offset = 0;
        if (clearRows) {
            resetResults();
            sharedTotal = -1;
        }
        queueSearch();
    }

    signal fetchAheadRequested()
    onFetchAheadRequested: fetchAhead()
    function fetchAhead() {
        if (visible && online && more && !busy && !errorMessage && results.height > 0
                && results.contentY - results.originY + results.height + 6 * 48 >= loaded * 48)
            search();
    }

    function search() {
        debounce.stop();
        if (visible && online && bridge && !pending) {
            errorMessage = "";
            pending = bridge.search(installationId, searchText.trim().slice(0, 120), kind, offset, areaId, domain);
        }
    }

    function emptyMessage() {
        if (sharedTotal === 0 && viewMode === "all")
            return qsTr("Home Assistant has no entities to display.");
        if (sharedTotal === 0 || (sharedTotal < 0 && !searchText.trim() && kind === "all" && !areaId && !domain))
            return qsTr("This installation is sharing no entities with this PC. In Home Assistant, open WHAT → Configure → Shared entities.");
        if (searchText.trim() || areaId || domain)
            return qsTr("No entities match these filters.");
        if (actionTargets)
            return qsTr("No shared entity has a supported action this PC can use with this widget.");
        if (kind === "light")
            return qsTr("This installation is sharing no lights with this PC.");
        return qsTr("No available entities fit this widget.");
    }

    onInitialInstallationChanged: selectedInstallationId = ""
    onInstallationIdChanged: {
        areas = [];
        areaId = "";
        domains = [];
        domain = "";
        viewMode = "";
        firstPage(true);
    }
    onAreaIdChanged: firstPage(false)
    onSearchTextChanged: firstPage(false)
    onDomainChanged: firstPage(false)
    onKindChanged: firstPage(true)
    onOnlineChanged: {
        if (!online) {
            areas = [];
            areaId = "";
            domains = [];
            domain = "";
            viewMode = "";
        }
        firstPage(true);
    }
    onVisibleChanged: {
        // The compact Sensor Browser shows the preview in place of the list.
        if (!liveResults) firstPage(true);
        else if (!visible) {
            debounce.stop();
            cancelPending();
        } else if (offset === 0) queueSearch();
        else Qt.callLater(fetchAheadRequested);
    }
    Component.onCompleted: {
        completed = true;
        firstPage(true);
        if (online && showSearchField)
            query.forceActiveFocus();
    }
    Component.onDestruction: cancelPending()

    Connections {
        target: picker.pending ? picker.bridge : null
        function onResult(requestId, ok, payload) {
            if (!requestId || picker.pending !== requestId)
                return;
            picker.pending = "";
            // The route rate limit includes other dashboard reads. Retry only
            // this search, keeping the same offset, filters and loaded rows.
            if (!ok && payload.code === "busy" && picker.busyReplies < 3
                    && picker.visible && picker.online) {
                searchRetry.interval = 250 * (1 << picker.busyReplies);
                ++picker.busyReplies;
                searchRetry.restart();
                return;
            }
            picker.busyReplies = 0;
            if (!ok) {
                if (!picker.offset) picker.resetResults();
                picker.errorMessage = payload.message || qsTr("Could not load entities.");
                return;
            }
            picker.resultInstallationId = picker.installationId;
            const batch = payload.rows || [];
            const initial = picker.offset === 0;
            if (initial) picker.resetResults();
            picker.total = payload.total || 0;
            picker.sharedTotal = payload.shared_total ?? -1;
            picker.areas = payload.areas || [];
            picker.domains = payload.domains || [];
            picker.viewMode = payload.view_mode || "";
            if (picker.domain && !picker.domains.includes(picker.domain)) {
                picker.domain = "";
                return;
            }
            if (picker.areaId && !picker.areas.some(area => area.id === picker.areaId)) {
                picker.areaId = "";
                return;
            }
            // Servers can shorten a batch to fit the wire budget. Advance by the
            // raw response length even when a changing catalogue repeats an ID.
            if (!batch.length && picker.more) {
                picker.total = picker.offset;
                return;
            }
            for (const row of batch) {
                if (!row.entity_id || picker.seen.has(row.entity_id)) continue;
                picker.seen.add(row.entity_id);
                picker.rows.push(row);
                rowModel.append({slot: picker.rows.length - 1});
            }
            picker.offset += batch.length;
            if (initial) {
                results.currentIndex = picker.loaded ? 0 : -1;
                results.positionViewAtBeginning();
            }
            Qt.callLater(picker.fetchAheadRequested);
        }
    }

    Timer {
        id: searchRetry
        repeat: false
        onTriggered: picker.search()
    }

    Timer {
        id: debounce
        interval: 180
        onTriggered: picker.search()
    }

    InputField {
        id: query
        visible: picker.showSearchField
        objectName: "desktopEntitySearch"
        Layout.fillWidth: true
        enabled: picker.online
        placeholderText: qsTr("Search by name, entity ID, area or device…")
        Accessible.name: qsTr("Search entities by name, ID, device, area or integration")
        ToolTip.text: Accessible.name
        rightPadding: clearQuery.visible ? clearQuery.width + Theme.spaceS : leftPadding
        maximumLength: 120
        onAccepted: {
            if (debounce.running || picker.errorMessage)
                picker.search();
            else
                picker.chooseCurrent();
        }
        Keys.onDownPressed: if (!picker.replacing && results.count) {
            results.currentIndex = 0;
            results.forceActiveFocus(Qt.TabFocusReason);
        }

        QuietButton {
            id: clearQuery
            objectName: "desktopEntityClearSearch"
            visible: query.text.length > 0
            compact: true
            glyph: "close"
            Accessible.name: qsTr("Clear entity search")
            anchors.right: parent.right
            anchors.rightMargin: Theme.spaceXs
            anchors.verticalCenter: parent.verticalCenter
            onClicked: {
                query.clear();
                query.forceActiveFocus();
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: width >= 560 ? 3 : width >= 360 ? 2 : 1
        columnSpacing: Theme.spaceS
        rowSpacing: Theme.spaceXs

        ChoiceBox {
            id: house
            objectName: "desktopEntityInstallation"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: 1
            Accessible.name: qsTr("Home Assistant installation")
            model: picker.installations
            textRole: "displayName"
            currentIndex: picker.installations.findIndex(entry => entry.id === picker.installationId)
            displayText: currentIndex < 0 ? qsTr("Choose an installation") : currentText
            onActivated: index => picker.selectedInstallationId = picker.installations[index].id
        }
        ChoiceBox {
            objectName: "desktopEntityArea"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: 1
            visible: picker.online && picker.areas.length > 0
            Accessible.name: qsTr("Filter by Home Assistant area")
            model: picker.areaChoices
            textRole: "name"
            currentIndex: picker.areaChoices.findIndex(area => area.id === picker.areaId)
            onActivated: index => picker.areaId = picker.areaChoices[index].id
        }
        ChoiceBox {
            objectName: "desktopEntityDomain"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: 1
            visible: picker.online && picker.kind !== "light" && picker.domains.length > 1
            Accessible.name: qsTr("Filter by entity type")
            model: picker.domainChoices
            textRole: "name"
            currentIndex: picker.domainChoices.findIndex(entry => entry.id === picker.domain)
            onActivated: index => picker.domain = picker.domainChoices[index].id
        }
    }

    PanelLabel {
        objectName: "desktopEntitySearchStatus"
        Layout.fillWidth: true
        visible: text.length > 0
        text: !picker.installations.length ? qsTr("Pair a Home Assistant installation in WHAT Settings.")
              : !picker.installation.id ? qsTr("Choose a configured installation.")
              : !picker.installation.enabled ? qsTr("%1 is disabled in WHAT Settings.").arg(picker.installation.displayName)
              : !picker.installation.connected ? qsTr("%1 is offline.").arg(picker.installation.displayName)
              : !picker.installation.supported ? qsTr("%1 is connected. Waiting for Desktop sharing. If this persists, update the WHAT integration on this installation and restart Home Assistant.").arg(picker.installation.displayName)
              : picker.replacing ? qsTr("Searching…") : picker.errorMessage ? picker.errorMessage
              : !picker.loaded ? picker.emptyMessage()
              : picker.more ? (picker.busy ? qsTr("%1 of %2 entities · Loading more…") : qsTr("%1 of %2 entities")).arg(picker.loaded).arg(picker.total)
              : qsTr("%1 entities").arg(picker.loaded)
    }

    QuietButton {
        visible: picker.online && !picker.busy && !!picker.errorMessage
        text: picker.offset ? qsTr("Retry loading more") : qsTr("Retry search")
        onClicked: picker.search()
    }

    QuietButton {
        visible: picker.online && picker.installation.webAvailable === true && !picker.busy && !picker.errorMessage
                 && !picker.loaded && !picker.searchText && !picker.domain && !picker.areaId
                 && (picker.actionTargets || (picker.sharedTotal === 0 && picker.viewMode !== "all"))
        text: qsTr("Open WHAT in Home Assistant")
        onClicked: picker.bridge.openPage(picker.installationId, "what-integration")
    }

    QuietButton {
        visible: picker.online && picker.actionTargets && !picker.busy && !picker.errorMessage && !picker.loaded
        text: qsTr("Choose a displayed entity instead")
        onClicked: picker.browseReadingsRequested()
    }

    ListView {
        id: results
        objectName: "desktopEntityResults"
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 0
        Layout.preferredHeight: 330
        enabled: picker.online && !picker.replacing
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: rowModel
        cacheBuffer: 4 * 48
        onContentYChanged: if (picker.more && !picker.busy) Qt.callLater(picker.fetchAheadRequested)
        onHeightChanged: Qt.callLater(picker.fetchAheadRequested)
        reuseItems: true
        keyNavigationEnabled: true
        highlightMoveDuration: 0
        Keys.onUpPressed: event => {
            if (currentIndex <= 0)
                picker.focusSearch();
            else
                event.accepted = false;
        }
        Keys.onReturnPressed: picker.chooseCurrent()
        Keys.onEnterPressed: picker.chooseCurrent()
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            id: result
            required property int slot
            readonly property var modelData: (!pooled && picker.rows[slot]) || ({entity_id: ""})
            required property int index
            property bool pooled: false
            ListView.onPooled: pooled = true
            ListView.onReused: pooled = false
            readonly property var liveRow: feed.item?.row ?? ({})
            readonly property bool snapshotOnly: feed.item?.limitReached === true
            readonly property var reading: liveRow.entity_id || liveRow.available === false ? liveRow : modelData
            Loader {
                id: feed
                active: picker.liveResults && picker.visible && picker.online && !picker.replacing && !result.pooled && !!result.modelData.entity_id
                        && picker.resultInstallationId === picker.installationId
                        && result.y < results.contentY + results.height && result.y + result.height > results.contentY
                sourceComponent: EntitySubscription {
                    bridge: picker.bridge
                    binding: Bindings.saved({id: picker.resultInstallationId}, result.modelData)
                    watching: true
                }
            }
            width: results.width
            height: 48
            verticalPadding: Theme.spaceXs
            leftPadding: Theme.spaceS
            rightPadding: Theme.spaceL
            Accessible.name: modelData.name || modelData.entity_id
            Accessible.description: [modelData.entity_id, modelData.area, modelData.device].filter(Boolean).join(", ")
            onClicked: if (modelData.entity_id) picker.chosen(picker.installation, modelData)
            background: Rectangle {
                color: result.modelData.entity_id === picker.selectedEntityId ? Theme.selected
                       : result.hovered || result.visualFocus || (results.activeFocus && results.currentIndex === result.index)
                       ? Theme.hover : Theme.field
            }
            ToolTip.delay: Theme.toolTipDelay
            ToolTip.visible: hovered && ToolTip.text.length > 0
            ToolTip.text: [modelData.entity_id, modelData.area, modelData.device,
                           reading.actions?.length ? qsTr("Control enabled") : ""].filter(Boolean).join(" · ")
            contentItem: RowLayout {
                spacing: Theme.spaceM
                Glyph {
                    iconLibrary: picker.iconLibrary
                    Layout.preferredWidth: 20
                    Layout.preferredHeight: 20
                    ink: Theme.secondary
                    name: Bindings.entityIcon(result.modelData)
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 1
                    PanelLabel {
                        Layout.fillWidth: true
                        color: Theme.ink
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                        text: result.modelData.name || result.modelData.entity_id
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                    PanelLabel {
                        Layout.fillWidth: true
                        color: Theme.muted
                        text: result.snapshotOnly ? qsTr("Snapshot · %1").arg(result.modelData.entity_id) : result.modelData.entity_id
                        wrapMode: Text.NoWrap
                        elide: Text.ElideMiddle
                        maximumLineCount: 1
                    }
                }
                ColumnLayout {
                    visible: results.width >= 480
                    Layout.fillWidth: false
                    Layout.preferredWidth: Math.min(174, results.width * 0.24)
                    Layout.minimumWidth: 0
                    spacing: 1
                    PanelLabel {
                        Layout.fillWidth: true
                        text: result.modelData.area || ""
                        wrapMode: Text.NoWrap
                        maximumLineCount: 1
                        elide: Text.ElideRight
                    }
                    PanelLabel {
                        Layout.fillWidth: true
                        text: result.modelData.device || ""
                        wrapMode: Text.NoWrap
                        color: Theme.muted
                        maximumLineCount: 1
                        elide: Text.ElideRight
                    }
                }
                PanelLabel {
                    Layout.preferredWidth: Math.min(105, results.width * 0.16)
                    Layout.minimumWidth: 0
                    horizontalAlignment: Text.AlignRight
                    color: result.snapshotOnly || result.reading.available === false ? Theme.muted : Theme.secondary
                    text: result.reading.available === false ? qsTr("Unavailable")
                          : [Bindings.readable(result.reading.state ?? "", undefined, result.reading), result.reading.unit]
                              .filter(value => value != null && value !== "").join(" ")
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
        }
    }

}
