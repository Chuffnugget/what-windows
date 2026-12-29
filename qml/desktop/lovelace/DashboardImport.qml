pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../widgets/homeassistant"
import "DashboardSelection.js" as Selection

ColumnLayout {
    id: picker
    objectName: "dashboardPicker"
    required property var bridge
    required property var backend
    required property string initialHome
    required property bool refreshing
    required property bool allowCard
    required property var previous
    required property var previousCard
    signal canceled()
    signal prepared(string yaml, string home, string title, var origin, var warnings, var cardHint)

    spacing: Theme.spaceM
    readonly property var homes: bridge?.installations || []
    property string home: ""
    readonly property var site: homes.find(entry => entry.id === home)
    readonly property string unavailable: !site ? qsTr("Choose a paired home to browse dashboards, or go back to paste YAML.")
        : !site.enabled || !site.connected ? qsTr("This home is offline. Connect to Home Assistant and try again.")
        : !site.supported ? qsTr("Enable WHAT Desktop access for this paired connection to browse dashboards.")
        : !site.dashboardImport ? qsTr("Update the WHAT integration, then open Configure → Shared entities for this PC in Home Assistant. Enable View all entities and Allow dashboard imports, or paste YAML instead.")
        : ""
    property bool started: false
    property string ticket: ""
    property string encoding: ""
    property string error: ""
    property string note: ""
    property var boards: []
    property int boardIndex: -1
    readonly property var board: boards[boardIndex] || null
    property var document: null
    readonly property var tabs: Selection.views(document)
    property var selected: []
    property bool followAll: false
    property bool single: false
    property int tabIndex: -1
    readonly property var cards: single ? Selection.cards(document, tabIndex) : []
    property int cardIndex: -1
    property var draft: null
    readonly property string accessKey: JSON.stringify([home, unavailable])

    function stop() {
        const request = ticket;
        ticket = "";
        if (request && bridge) bridge.cancel(request);
        if (encoding && picker.backend)
            picker.backend.cancelLovelaceYaml(encoding);
        encoding = "";
        draft = null;
    }
    function reset() {
        stop();
        document = null;
        error = "";
        note = "";
        selected = [];
        followAll = false;
        single = false;
        tabIndex = -1;
        cardIndex = -1;
    }
    function list() {
        reset();
        boardIndex = -1;
        boards = [];
        if (!unavailable) ticket = bridge.listDashboards(home);
    }
    function choose(index) {
        reset();
        boardIndex = index;
        if (board && !unavailable) ticket = bridge.fetchDashboard(home, board.url_path);
    }
    function restoreTabs() {
        const same = home === initialHome && board.url_path === previous?.urlPath;
        const restored = Selection.restore(tabs, same ? previous : null);
        selected = restored.selected;
        followAll = restored.all;
        if (same && allowCard && previousCard) {
            single = true;
            const tab = Selection.restore(tabs, previousCard.tab);
            tabIndex = tab.selected[0] ?? -1;
            cardIndex = Selection.restoreCard(document, cards, previousCard);
            if (tabIndex < 0)
                note = qsTr("The previous tab is missing or ambiguous. Choose a tab and a card.");
            else if (cardIndex < 0)
                note = qsTr("The previous card changed or is unavailable. Choose a card again.");
            return;
        }
        tabIndex = selected[0] ?? 0;
        if (restored.missing)
            note = qsTr("Some tabs are missing or cannot be identified. Select the tabs you want to keep.");
    }
    function review() {
        if (!document || ticket || encoding || unavailable || !board) return;
        if (single && (!allowCard || !cards[cardIndex])) return;
        const selection = Selection.select(document, selected, single ? cards[cardIndex].path : [], board.url_path);
        error = selection.error;
        if (error) return;
        draft = {origin:Selection.origin(board.url_path, tabs, selected, followAll), warnings:selection.warnings,
            cardHint:single ? Selection.rememberCard(board.url_path, tabs, cards[cardIndex].path, selection.document) : null};
        encoding = picker.backend.encodeLovelaceAsync(selection.document);
    }
    Component.onCompleted: {
        home = initialHome || (homes.length === 1 ? homes[0].id : "");
        started = true;
        list();
    }
    Component.onDestruction: { started = false; stop(); }
    onAccessKeyChanged: if (started) list()
    Connections {
        target: picker.ticket ? picker.bridge : null
        function onResult(id, ok, payload) {
            if (!picker.ticket || id !== picker.ticket) return;
            picker.ticket = "";
            if (!ok) {
                picker.error = payload.message || qsTr("Could not read this dashboard. Check the connection and try again.");
                return;
            }
            if (!picker.board) {
                picker.boards = Array.from(payload.data?.dashboards || []);
                if (!picker.boards.length) {
                    picker.error = qsTr("No saved dashboards are available for this PC.");
                    return;
                }
                if (picker.home === picker.initialHome && typeof picker.previous?.urlPath === "string") {
                    const index = picker.boards.findIndex(row => row.url_path === picker.previous.urlPath);
                    if (index >= 0) picker.choose(index);
                    else picker.note = qsTr("The previous dashboard is unavailable. Choose another dashboard to continue.");
                }
                return;
            }
            picker.document = payload.data;
            if (!picker.tabs.length) {
                picker.error = qsTr("This dashboard has no saved tabs.");
                return;
            }
            picker.restoreTabs();
        }
    }
    Connections {
        target: picker.backend
        function onLovelaceParsed(id, result) {
            if (!picker.encoding || id !== picker.encoding) return;
            picker.encoding = "";
            if (result.error || !result.yaml) {
                picker.error = result.error || qsTr("Could not prepare this selection. Try fewer tabs.");
                return;
            }
            picker.prepared(result.yaml, picker.home, picker.board.title, picker.draft.origin,
                            picker.draft.warnings, picker.draft.cardHint);
        }
    }

    component Heading: PanelLabel {
        color: Theme.ink
        font.pixelSize: Theme.fontBody
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        maximumLineCount: 1
    }
    component PaneBox: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.canvas
        border.color: Theme.outline
        Layout.fillHeight: true
        Layout.fillWidth: true
    }
    component PickerRow: ItemDelegate {
        id: row
        required property int index
        required property var modelData
        required property string title
        required property string detail
        property bool tick: false
        implicitWidth: ListView.view?.width ?? 0
        implicitHeight: Math.max(Theme.controlHeight + Theme.spaceL, contentItem.implicitHeight + verticalPadding * 2)
        verticalPadding: Theme.spaceS
        hoverEnabled: true
        checkable: tick
        checked: tick && highlighted
        Accessible.role: tick ? Accessible.CheckBox : Accessible.ListItem
        Accessible.name: title + " " + detail
        Accessible.selectable: !tick
        Accessible.selected: !tick && highlighted
        Accessible.checkable: tick
        Accessible.checked: checked
        background: Rectangle {
            radius: Theme.cornerRadius
            color: row.highlighted ? Theme.selected : row.hovered ? Theme.hover : "transparent"
            border.color: row.visualFocus ? Theme.accent : "transparent"
        }
        contentItem: RowLayout {
            spacing: Theme.spaceM
            OptionCheckBox {
                visible: row.tick
                checked: row.highlighted
                implicitWidth: 20
                indicatorCentered: true
                focusPolicy: Qt.NoFocus
                Accessible.ignored: true
                onClicked: row.click()
            }
            ColumnLayout {
                spacing: 1
                Heading { Layout.fillWidth: true; text: row.title }
                PanelLabel { Layout.fillWidth: true; text: row.detail; elide: Text.ElideRight; maximumLineCount: 1 }
            }
        }
    }

    RowLayout {
        Glyph { name: "dashboard"; ink: Theme.accent }
        Heading {
            Layout.fillWidth: true
            font.pixelSize: Theme.fontSection
            text: picker.refreshing ? qsTr("Refresh from Home Assistant") : qsTr("Import from Home Assistant")
        }
        QuietButton {
            objectName: "dashboardBack"
            text: qsTr("Back to editor")
            onClicked: picker.canceled()
        }
    }
    PanelLabel {
        Layout.fillWidth: true
        text: picker.single ? qsTr("Select a card to copy. Protected and conditional groups stay together.")
            : picker.refreshing
            ? qsTr("Choose what will replace your local dashboard. WHAT keeps a backup profile and any widgets on the grid. Home Assistant stays unchanged.")
            : qsTr("Choose a dashboard, then select the tabs to copy into a new WHAT profile. You can edit the copy independently.")
    }
    RowLayout {
        PanelLabel { text: qsTr("Home") }
        ChoiceBox {
            objectName: "dashboardHome"
            Layout.fillWidth: true
            model: picker.homes
            textRole: "displayName"
            currentIndex: picker.homes.findIndex(item => item.id === picker.home)
            displayText: currentIndex < 0 ? qsTr("Choose a home") : currentText
            Accessible.name: qsTr("Import from home")
            onActivated: index => picker.home = picker.homes[index].id
        }
        QuietButton {
            objectName: "dashboardReload"
            text: qsTr("Reload list")
            enabled: !picker.unavailable && !picker.encoding
            onClicked: picker.list()
        }
    }
    RowLayout {
        Layout.fillHeight: true
        spacing: Theme.spaceM
        enabled: !picker.encoding
        PaneBox {
            Layout.preferredWidth: 330
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceM
                Heading { text: qsTr("Dashboards"); Layout.preferredHeight: Theme.controlHeight; verticalAlignment: Text.AlignVCenter }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: Theme.spaceS
                    model: picker.boards
                    currentIndex: picker.boardIndex
                    ScrollBar.vertical: ScrollBar {}
                    delegate: PickerRow {
                        objectName: "dashboardRow" + index
                        title: modelData.title
                        detail: "/" + (modelData.url_path || "lovelace")
                        highlighted: picker.boardIndex === index
                        onClicked: picker.choose(index)
                    }
                }
            }
        }
        PaneBox {
            Layout.preferredWidth: 550
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceM
                RowLayout {
                    Layout.fillWidth: true
                    Heading {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.controlHeight
                        verticalAlignment: Text.AlignVCenter
                        text: picker.single ? qsTr("One card") : qsTr("Tabs")
                    }
                    QuietButton {
                        visible: !!picker.tabs.length && !picker.single
                        text: picker.selected.length === picker.tabs.length ? qsTr("Clear all") : qsTr("Select all")
                        onClicked: {
                            picker.error = "";
                            picker.followAll = false;
                            picker.selected = picker.selected.length === picker.tabs.length ? [] : picker.tabs.map(row => row.index);
                            picker.note = "";
                        }
                    }
                    QuietButton {
                        objectName: "dashboardMode"
                        visible: picker.allowCard && !!picker.tabs.length
                        text: picker.single ? qsTr("Choose tabs") : qsTr("Pick one card")
                        onClicked: {
                            picker.single = !picker.single;
                            picker.note = "";
                            picker.cardIndex = -1;
                            picker.error = "";
                        }
                    }
                }
                ChoiceBox {
                    visible: picker.single
                    Layout.fillWidth: true
                    model: picker.tabs
                    textRole: "title"
                    currentIndex: picker.tabIndex
                    Accessible.name: qsTr("Tab containing the card")
                    onActivated: index => {
                        picker.cardIndex = -1;
                        picker.tabIndex = index;
                        picker.error = "";
                        picker.note = "";
                    }
                }
                PanelLabel {
                    visible: !!text
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: picker.unavailable || (picker.ticket ? (picker.board ? qsTr("Reading dashboard…") : qsTr("Finding dashboards…"))
                        : !picker.board ? qsTr("Choose a dashboard to see its tabs.")
                        : picker.single && !picker.cards.length ? qsTr("No importable cards on this tab.") : "")
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: count > 0
                    clip: true
                    spacing: Theme.spaceS
                    model: picker.single ? picker.cards : picker.tabs
                    ScrollBar.vertical: ScrollBar {}
                    delegate: PickerRow {
                        objectName: "dashboardChoice" + index
                        title: modelData.title || qsTr("Untitled")
                        tick: !picker.single
                        highlighted: picker.single ? picker.cardIndex === index : picker.selected.includes(index)
                        detail: picker.single ? modelData.type || "" : [modelData.path ? "/" + modelData.path : "",
                            modelData.cardCount === 1 ? qsTr("1 card") : qsTr("%1 cards").arg(modelData.cardCount ?? 0),
                            modelData.subview ? qsTr("Subview") : "",
                            modelData.hidden ? qsTr("Hidden") : "", modelData.restricted ? qsTr("Restricted") : ""].filter(Boolean).join("  ·  ")
                        onClicked: {
                            picker.error = "";
                            picker.note = "";
                            if (picker.single) picker.cardIndex = index;
                            else {
                                picker.followAll = false;
                                picker.selected = highlighted ? picker.selected.filter(i => i !== index) : picker.selected.concat(index);
                            }
                        }
                    }
                }
                OptionCheckBox {
                    objectName: "dashboardFollowAll"
                    Layout.fillWidth: true
                    visible: !picker.single && picker.tabs.length > 0
                    enabled: picker.selected.length === picker.tabs.length
                    checked: picker.followAll
                    text: qsTr("Include new tabs on refresh")
                    ToolTip.text: enabled ? qsTr("Clear to keep a fixed selection of the current tabs.")
                        : qsTr("Select all current tabs first.")
                    onToggled: picker.followAll = checked
                }
            }
        }
    }
    PanelLabel {
        Layout.fillWidth: true
        visible: !!text
        color: picker.error ? Theme.error : Theme.warning
        text: picker.error || picker.note
        maximumLineCount: 3
        elide: Text.ElideRight
    }
    RowLayout {
        PanelLabel {
            Layout.fillWidth: true
            text: picker.single ? qsTr("Add one card to the current grid")
                : picker.tabs.length === 1 ? (picker.selected.length ? qsTr("1 tab selected") : qsTr("Select a tab"))
                : picker.tabs.length ? qsTr("%1 of %2 tabs selected").arg(picker.selected.length).arg(picker.tabs.length) : ""
        }
        ActionButton {
            objectName: "dashboardReview"
            primary: true
            text: picker.encoding ? qsTr("Preparing…") : picker.refreshing ? qsTr("Review changes") : qsTr("Preview import")
            enabled: !picker.unavailable && !picker.ticket && !picker.encoding && (picker.single ? !!picker.cards[picker.cardIndex] : !!picker.selected.length)
            onClicked: picker.review()
        }
    }
}
