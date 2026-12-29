pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"
import "../components"
import "../sensors"

ColumnLayout {
    id: sensorsPage

    objectName: "sensorsPage"
    required property var controller
    property bool active: visible
    readonly property bool browsingHomeAssistant: origin.currentIndex === 1
    function showPcReadings() { origin.currentIndex = 0; }
    onBrowsingHomeAssistantChanged: {
        if (!ready) return;
        if (browsingHomeAssistant) {
            filterDelay.stop();
            expandedId = "";
            stopScrolling();
        } else {
            applyFilters();
        }
    }
    readonly property var status: controller.info
    readonly property string publishingHelp: qsTr("Fast uses a %1 ms interval for numeric readings and skips automatic minimum changes. Expand a sensor for its effective settings. Local sampling stays the same")
        .arg(status.publishingHighMs)
    property bool ready: false
    // One scroll follower for the expanded editor, shared by recycled rows.
    property ExpansionScroll expansionScroll: ExpansionScroll {
        targetItem: null
        expanded: sensorsPage.expandedId.length > 0
    }
    property string expandedId: ""
    readonly property bool readingsActive: active && visible && !browsingHomeAssistant
    onExpandedIdChanged: if (!expandedId) controller.requestHaEntity({})
    onReadingsActiveChanged: if (!readingsActive && ready) controller.requestHaEntity({})
    property bool bulkOpen: false
    property bool displaysOpen: false
    property var pendingColours: ({})
    readonly property bool listLoading: !ready || controller.browserLoading
    property Item backdropSource: null
    signal iconRequested(string sensorId, string sensorName, bool appIcon, bool replaceDefault)
    signal customSensorRequested
    signal customLibraryRequested
    signal customEditRequested(string identifier)
    spacing: 6

    ContextMenu {
        id: iconMenu

        objectName: "sensorIconMenu"
        enabled: sensorsPage.readingsActive && !sensorsPage.listLoading
        onEnabledChanged: if (!enabled && visible) close()
        property string sensorId: ""
        property string sensorName: ""

        ContextMenuItem {
            objectName: "setReadingAppIcon"
            text: "Set App Icon…"
            onTriggered: sensorsPage.iconRequested(iconMenu.sensorId, iconMenu.sensorName, true, true)
        }

        ContextMenuItem {
            objectName: "setReadingTrayIcon"
            text: "Set System Tray Icon…"
            onTriggered: sensorsPage.iconRequested(iconMenu.sensorId, iconMenu.sensorName, false, true)
        }

        ContextMenuItem {
            objectName: "addReadingAppIcon"
            text: "Add App Icon…"
            onTriggered: sensorsPage.iconRequested(iconMenu.sensorId, iconMenu.sensorName, true, false)
        }

        ContextMenuItem {
            objectName: "addReadingTrayIcon"
            text: "Add System Tray Icon…"
            onTriggered: sensorsPage.iconRequested(iconMenu.sensorId, iconMenu.sensorName, false, false)
        }
    }

    Connections {
        target: sensorsPage.controller

        function onLocalIcueReply(id, ok, message) {
            // Replies can arrive after an expanded row has closed or been recycled.
            const colour = sensorsPage.pendingColours[id];
            if (colour === undefined)
                return;
            delete sensorsPage.pendingColours[id];
            if (ok)
                sensorsPage.controller.colourPalette.remember(colour);
        }
    }

    readonly property var sourceFilters: ({
        what: whatFilter,
        wallpaper: wallpaperFilter,
        beacn: beacnFilter,
        voicemeeter: voicemeeterFilter,
        coretemp: coretempFilter,
        obs: obsFilter,
        network: networkFilter,
        flux: fluxFilter,
        hwinfo: hwinfoFilter,
        windows: windowsFilter,
        icue: icueFilter,
        nvidia: nvidiaFilter,
        custom: customFilter
    })

    // Restore the filters before allowing their change handlers to submit a search.
    Component.onCompleted: {
        search.text = status.browserQuery;
        const enabledSources = status.browserSource.split(",");
        for (const key of Object.keys(sourceFilters))
            sourceFilters[key].checked = status.browserSource === "all" || enabledSources.includes(key);
        sharingFilter.currentIndex = status.browserUnshared ? 2 : status.browserSelected ? 1 : 0;
        favouriteFilter.checked = status.browserFavourites;
        Qt.callLater(function () {
            sensorsPage.ready = true;
        });
    }

    // C++ filters the catalogue on its worker; QML only submits the current controls.
    function applyFilters() {
        if (!ready || browsingHomeAssistant)
            return;
        const keys = Object.keys(sourceFilters);
        const sources = keys.filter(key => sourceFilters[key].checked);
        const source = sources.length === keys.length ? "all" : sources.length ? sources.join(",") : "none";
        const changed = search.text !== status.browserQuery
            || source !== status.browserSource
            || (sharingFilter.currentIndex === 1) !== status.browserSelected
            || (sharingFilter.currentIndex === 2) !== status.browserUnshared
            || favouriteFilter.checked !== status.browserFavourites;
        controller.setBrowserFilters(search.text,
            source,
            sharingFilter.currentIndex === 1,
            favouriteFilter.checked,
            sharingFilter.currentIndex === 2);
        stopScrolling();
        // Initial filter setup can complete after a row has already opened.
        if (changed) {
            expandedId = "";
            sensorList.positionViewAtBeginning();
        }
    }

    function stopScrolling() {
        // Explicit list actions take priority over a pending scroll refresh.
        sensorWheel.cancelWheel();
        sensorList.cancelFlick();
        wheelQuiet.stop();
        controller.setBrowserInteracting(false);
    }

    // Keep the transition flag set until ListView consumes the cached model change.
    function foldCategory(category, close) {
        sensorList.categoryChange = true;
        controller.setCategoryCollapsed(category, close);
        stopScrolling();
        sensorList.forceLayout();
        sensorList.categoryChange = false;
    }

    function foldGroups(close) {
        stopScrolling();
        expandedId = "";
        // Bulk folding changes the meaning/range of the old scroll position.
        // Anchor to the first group before removing rows, so an off-screen
        // delegate or unfinished flick cannot leave the viewport empty.
        sensorList.positionViewAtBeginning();
        sensorList.categoryChange = true;
        controller.collapseCategories(close);
        sensorList.forceLayout();
        sensorList.positionViewAtBeginning();
        sensorList.categoryChange = false;
    }

    function rowName(row) {
        if (!row.header || row.depth > 0)
            return row.name;
        const module = ({
                what: "WHAT",
                hwinfo: "HWiNFO",
                coretemp: "Core Temp",
                obs: "OBS Studio",
                network: "PC connectivity",
                flux: "f.lux",
                beacn: "BEACN",
                voicemeeter: "Voicemeeter",
                windows: "Windows",
                icue: "iCUE",
                nvidia: "NVIDIA",
                wallpaper: "Wallpaper Engine"
            })[(row.category || "").split(" / ")[0]];
        return module
            && row.name !== module
            && !row.name.startsWith(module + " / ")
            ? module + " / " + row.name
            : row.name;
    }

    // A control may accept changes without reporting a current selection or colour.
    // Return null for controls with a normal reading (e.g. a headset switch).
    function controlSummary(row, value, available) {
        if (row.control === "flux")
            return row.localOnly ? qsTr("This PC only")
                : !status.fluxControlsAvailable ? qsTr("Unavailable")
                : row.haAllowed ? qsTr("HA button") : qsTr("HA control off");
        if (row.control === "custom")
            return available ? qsTr("Run Command") : qsTr("Disabled");
        if (!available)
            return row.busy ? qsTr("Updating…")
                : row.pending ? qsTr("Review display change") : qsTr("Unavailable");
        if (row.control === "beacn") {
            const control = row.beacn;
            if (control.kind === "button")
                return qsTr("Action");
            if (control.value === undefined || control.value === null || control.value === "") {
                if (control.kind === "select")
                    return control.options?.length ? qsTr("Choose…") : qsTr("No choices");
                return qsTr("Value unknown");
            }
            if (control.kind === "switch")
                return control.value ? qsTr("On") : qsTr("Off");
            return String(control.value);
        }
        if (row.control === "rgb")
            return value ? String(value).toUpperCase() : qsTr("Set colour…");
        if (row.control === "release")
            return qsTr("Clear Override");
        if (row.control === "wallpaper")
            return qsTr("Playback");
        if (row.options) {
            const option = row.options.find(o => o.id === value);
            if (option)
                return option.name;
            if (row.choicePrompt)
                return row.choicePrompt;
        }
        return null;
    }

    function showValue(row) {
        if (!row.available || row.value === null || row.value === undefined)
            return {
                value: "Unavailable",
                unit: ""
            };
        if (row.kind === "binary")
            return {
                value: row.value ? "On" : "Off",
                unit: ""
            };
        if (row.kind === "number") {
            if (row.source === "flux" && row.unit === "K")
                return { value: Number(row.value).toFixed(0), unit: row.unit };
            if (row.source === "flux" && row.id === "flux_unit_fade")
                return { value: String(row.value).replace(".", Qt.locale().decimalPoint), unit: "" };
            // Temperatures use one decimal. Other whole readings stay compact.
            const temperature = ["C", "°C", "F", "°F", "K"].includes(row.unit);
            const rounded = Number(Number(row.value).toFixed(temperature ? 1 : 2));
            const decimals = temperature ? 1 : row.unit === "B" || Number.isInteger(rounded) ? 0
                : Math.abs(rounded * 10 - Math.round(rounded * 10)) < 1e-9 ? 1 : 2;
            return {
                value: rounded.toLocaleString(Qt.locale(), 'f', decimals),
                unit: row.unit || ""
            };
        }
        if (row.kind === "image")
            return {
                // The value is a large Base64 payload; show a label, never the blob.
                value: "Image",
                unit: ""
            };
        return {
            value: String(row.value) || "(empty)",
            unit: ""
        };
    }

    function humanValue(row) {
        if (!row.available || row.kind !== "number" || row.value === null)
            return null;
        const bits = row.unit === "bit/s" || row.unit === "b/s" || row.unit === "bps";
        const bytes = row.unit === "B" || row.unit === "B/s";
        if (!bits && !bytes)
            return null;
        const base = bits ? 1000 : 1024;
        let value = Number(row.value), index = 0;
        const units = bits
            ? ["bit/s", "kb/s", "Mb/s", "Gb/s", "Tb/s", "Pb/s", "Eb/s"]
            : ["B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"];
        if (!isFinite(value) || Math.abs(value) < base)
            return null;
        while (Math.abs(value) >= base && index < units.length - 1) {
            value /= base;
            ++index;
        }

        return {
            value: Number(value.toFixed(2)).toLocaleString(Qt.locale(), 'f', Number.isInteger(Number(value.toFixed(2))) ? 0 : 2).replace(/([.,]\d)0$/, "$1"),
            unit: units[index] + (!bits && row.unit === "B/s" ? "/s" : "")
        };
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.rightMargin: Theme.scrollGutter
        spacing: 6

        BrowserChoice {
            id: origin
            objectName: "sensorBrowserOrigin"
            implicitWidth: 136
            model: ["WHAT Windows", "Home Assistant"]
            Accessible.name: "Reading source"
            ToolTip.text: "Choose the PC or a Home Assistant installation."
        }

        InputField {
            id: search

            objectName: "sensorSearch"
            maximumLength: 512
            compact: true
            Layout.fillWidth: true
            leftPadding: 10
            rightPadding: 30
            color: Theme.ink
            placeholderTextColor: Theme.muted
            font.pixelSize: Theme.fontCaption
            placeholderText: sensorsPage.browsingHomeAssistant ? "Search entities by name or ID…" : "Search PC readings and controls…"
            selectByMouse: true

            onTextChanged: if (!sensorsPage.browsingHomeAssistant) filterDelay.restart()

            onAccepted: {
                filterDelay.stop();
                sensorsPage.applyFilters();
            }

            BrowserButton {
                objectName: "clearSensorSearch"
                anchors.right: parent.right
                anchors.rightMargin: 2
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28
                z: 1
                visible: search.text.length > 0
                text: "×"
                subtle: true
                help: "Clear the search."
                Accessible.name: "Clear search"

                onClicked: {
                    search.clear();
                    filterDelay.stop();
                    sensorsPage.applyFilters();
                    search.forceActiveFocus();
                }
            }
        }

        BrowserChoice {
            id: sharingFilter
            visible: !sensorsPage.browsingHomeAssistant

            objectName: "sharingFilter"
            implicitWidth: 117
            model: ["All Readings", "Shared", "Unshared"]
            ToolTip.text: qsTr("Filter readings by their sharing settings and control-only rows by their Home Assistant permissions.")
            onActivated: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: favouriteFilter
            visible: !sensorsPage.browsingHomeAssistant

            text: "Favourites"
            checkable: true
            Accessible.name: "Show Favourites"
            help: "Show only your favourite readings and controls."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            text: "Share…"
            visible: !sensorsPage.browsingHomeAssistant
            selected: sensorsPage.bulkOpen
            help: "Sharing actions for all, filtered or recommended sensors."
            onClicked: sensorsPage.bulkOpen = !sensorsPage.bulkOpen
        }
    }

    Timer {
        id: filterDelay

        // Coalesce edits in this event-loop turn without adding a typing delay.
        interval: 0
        onTriggered: sensorsPage.applyFilters()
    }

    Flow {
        objectName: "sensorFilterFlow"
        visible: !sensorsPage.browsingHomeAssistant
        Layout.rightMargin: Theme.scrollGutter
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 0
        spacing: Theme.spaceXs

        BrowserButton {
            id: whatFilter

            objectName: "whatFilter"
            text: "WHAT"
            checkable: true
            checked: true
            help: "Show or hide WHAT process, connection and module status."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: windowsFilter

            objectName: "windowsFilter"
            visible: sensorsPage.status.windowsEnabled
            text: "Windows"
            checkable: true
            checked: true
            help: "Show or hide Windows readings. This does not enable or disable the module."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: hwinfoFilter

            objectName: "hwinfoFilter"
            visible: sensorsPage.status.hwinfoEnabled
            text: "HWiNFO"
            checkable: true
            checked: true
            help: "Show or hide HWiNFO readings. This does not enable or disable the module."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: obsFilter

            objectName: "obsFilter"
            visible: sensorsPage.status.obsEnabled
            text: "OBS Studio"
            checkable: true
            checked: true
            help: "Show or hide OBS Studio readings."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: networkFilter

            objectName: "networkFilter"
            visible: sensorsPage.status.networkEnabled
            text: "PC connectivity"
            checkable: true
            checked: true
            help: "Show or hide PC connectivity readings."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: coretempFilter

            objectName: "coretempFilter"
            visible: sensorsPage.status.coretempEnabled
            text: "Core Temp"
            checkable: true
            checked: true
            help: "Show or hide Core Temp readings. This does not enable or disable the module."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: fluxFilter

            objectName: "fluxFilter"
            visible: sensorsPage.status.fluxEnabled
            text: "f.lux"
            checkable: true
            checked: true
            help: qsTr("Show f.lux readings, saved colour targets and Extended Controls.")
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: nvidiaFilter

            objectName: "nvidiaFilter"
            visible: sensorsPage.status.nvidiaEnabled
            text: "NVIDIA"
            checkable: true
            checked: true
            help: "Show or hide NVIDIA readings. This does not enable or disable the module."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: voicemeeterFilter
            objectName: "voicemeeterFilter"
            visible: sensorsPage.controller.voicemeeter.enabled === true
            text: "Voicemeeter"
            checkable: true
            checked: true
            help: "Show or hide Voicemeeter readings."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: beacnFilter

            objectName: "beacnFilter"
            visible: sensorsPage.controller.beacn.enabled === true
            text: "BEACN"
            checkable: true
            checked: true
            help: "Show or hide BEACN readings. This does not enable or disable the module."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: icueFilter

            objectName: "icueFilter"
            visible: sensorsPage.status.icueEnabled
            text: "iCUE"
            checkable: true
            checked: true
            help: "Show or hide iCUE readings. This does not enable or disable the module."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: wallpaperFilter

            objectName: "wallpaperFilter"
            visible: sensorsPage.controller.wallpaper.enabled === true
            text: "Wallpaper"
            checkable: true
            checked: true
            help: "Show or hide Wallpaper readings. This does not enable or disable the module."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            id: customFilter
            objectName: "customFilter"
            visible: sensorsPage.controller.customSources.enabled
            text: "Custom"
            checkable: true
            checked: true
            help: "Show or hide custom sensors and saved commands."
            onClicked: sensorsPage.applyFilters()
        }

        BrowserButton {
            objectName: "expandSensorGroups"
            text: "Expand Groups"
            subtle: true
            help: "Show the readings in every category."
            onClicked: sensorsPage.foldGroups(false)
        }

        BrowserButton {
            objectName: "collapseSensorGroups"
            text: "Collapse Groups"
            subtle: true
            help: "Fold every category to scan the device groups."
            onClicked: sensorsPage.foldGroups(true)
        }

        BrowserButton {
            visible: sensorsPage.controller.displays.enabled && windowsFilter.checked
            text: "Display Layouts"
            selected: sensorsPage.displaysOpen
            help: "Manage saved monitor arrangements or rescan connected monitors."
            onClicked: sensorsPage.displaysOpen = !sensorsPage.displaysOpen
        }
    }

    Flow {
        Layout.fillWidth: true
        visible: !sensorsPage.browsingHomeAssistant && sensorsPage.bulkOpen
        spacing: 5

        Repeater {
            model: ["Share Filtered", "Unshare Filtered", "Share Recommended", "Share All", "Unshare All"]

            BrowserButton {
                required property int index
                required property string modelData
                objectName: ["shareFiltered", "unshareFiltered", "shareRecommended", "shareAll", "unshareAll"][index]
                enabled: index >= 2 || (!filterDelay.running && !sensorsPage.listLoading)
                text: modelData
                help: index < 2
                    ? "Apply to every reading matching the current filters, including collapsed groups."
                    : "Apply to the full sensor catalogue."

                onClicked: {
                    // Only the applied filter defines the result set, including collapsed groups.
                    if (index < 2)
                        sensorsPage.controller.selectFiltered(index === 0);
                    else
                        sensorsPage.controller.selectSensors(["recommended", "all", "none"][index - 2]);
                }
            }
        }
    }

    DisplayControls {
        visible: !sensorsPage.browsingHomeAssistant && sensorsPage.displaysOpen && controller.displays.enabled && windowsFilter.checked
        controller: sensorsPage.controller
        backdropSource: sensorsPage.backdropSource
        animationsEnabled: Theme.animationsEnabled
        hoverDuration: Theme.timings.hover
    }

    Rectangle {
        visible: !sensorsPage.browsingHomeAssistant
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Theme.surface
        border.color: Theme.outline

        Item {
            id: columns

            // Let long names use more width, while keeping the value column nearby.
            // The remaining space belongs to values such as titles, URLs and paths.
            readonly property real nameWidth: Math.min(560,
                420 + Math.max(0, sensorList.width - 800) * 0.2,
                Math.max(0, sensorList.width - 150 - 176))
            readonly property int accessWidth: 66
            height: 27
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 1
            anchors.rightMargin: Theme.scrollGutter

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 28
                spacing: 0

                Item {
                    Layout.preferredWidth: columns.nameWidth - 28
                    Layout.maximumWidth: Layout.preferredWidth
                    Layout.preferredHeight: 18

                    Caption {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.rightMargin: columns.accessWidth + 20
                        anchors.verticalCenter: parent.verticalCenter
                        text: "WHAT WINDOWS READING / CONTROL"
                        elide: Text.ElideRight
                    }

                    Caption {
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        width: columns.accessWidth
                        text: "API ACCESS"
                        horizontalAlignment: Text.AlignHCenter
                        ToolTip.visible: apiAccessHover.hovered
                        ToolTip.text: "Read Only and Writable describe the underlying API's capabilities, not permissions you can change in WHAT. Home Assistant access is configured separately."
                        ToolTip.delay: Theme.toolTipDelay
                        ToolTip.timeout: Theme.toolTipTimeout

                        HoverHandler {
                            id: apiAccessHover
                        }
                    }
                }

                Caption {
                    text: "VALUE"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 150
                    Layout.minimumWidth: 150
                }

                Repeater {
                    model: ["LOCAL", "CLOUD"]

                    Item {
                        required property string modelData
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 18
                        PermissionBadge {
                            anchors.centerIn: parent
                            width: 40
                            compact: true
                            text: parent.modelData
                            access: parent.modelData === "LOCAL" ? PermissionBadge.Readings : PermissionBadge.Cloud
                            help: parent.modelData === "LOCAL"
                                ? qsTr("Checkboxes share readings over local connections. On and Off show the module’s local Home Assistant control permission.")
                                : qsTr("Checkboxes share readings over cloud connections, subject to module permissions. On and Off show the module’s cloud Home Assistant control permission.")
                        }
                    }
                }

                Caption {
                    text: "FAST"
                    Layout.preferredWidth: 44
                    horizontalAlignment: Text.AlignHCenter
                    ToolTip.text: sensorsPage.publishingHelp + "."
                    ToolTip.visible: fastHeadingHover.hovered

                    HoverHandler { id: fastHeadingHover }
                }

                Caption {
                    text: "FAV"
                    Layout.preferredWidth: 44
                    horizontalAlignment: Text.AlignHCenter
                }
            }
        }

        ListView {
            id: sensorList

            objectName: "sensorList"
            // Keep the last frame visible while new filters run, but never let
            // clicks change a reading belonging to the previous result set.
            enabled: !filterDelay.running && !sensorsPage.listLoading
            anchors.fill: parent
            anchors.topMargin: columns.height
            anchors.margins: 1
            anchors.rightMargin: Theme.scrollGutter
            clip: true
            reuseItems: true
            // Synchronous display margins retain the rows displaced by an editor.
            // Asynchronous cache requests can outlive their indices during a fold.
            property real editorSpace: 0
            cacheBuffer: 0
            displayMarginBeginning: 180
            displayMarginEnd: 180
            onEditorSpaceChanged: editorCacheUpdate.restart()

            Timer {
                id: editorCacheUpdate

                interval: 0
                // Delegate creation can change editorSpace during cache layout.
                onTriggered: sensorList.displayMarginEnd = 180 + Math.max(0, sensorList.editorSpace)
            }

            model: sensorsPage.ready ? sensorsPage.controller.sensorModel : null
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick
            acceptedButtons: Qt.LeftButton
            property bool categoryChange: false

            // View transitions animate the instantiated rows, leaving the cached
            // model update immediate and avoiding per-frame row-height layout.
            add: Transition {
                objectName: "categoryRowsAdded"
                enabled: sensorList.categoryChange && Theme.animationsEnabled

                NumberAnimation {
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: Theme.timings.panels
                    easing.type: Easing.OutCubic
                }

                NumberAnimation {
                    property: "revealOffset"
                    from: -16
                    to: 0
                    duration: Theme.timings.panels
                    easing.type: Easing.OutCubic
                }
            }

            remove: Transition {
                objectName: "categoryRowsRemoved"
                enabled: sensorList.categoryChange && Theme.animationsEnabled

                NumberAnimation {
                    property: "opacity"
                    to: 0
                    duration: Theme.timings.panels
                    easing.type: Easing.OutCubic
                }

                NumberAnimation {
                    property: "revealOffset"
                    to: -16
                    duration: Theme.timings.panels
                    easing.type: Easing.OutCubic
                }
            }

            displaced: Transition {
                objectName: "categoryRowsDisplaced"
                enabled: sensorList.categoryChange && Theme.animationsEnabled

                NumberAnimation {
                    property: "y"
                    duration: Theme.timings.lists
                    easing.type: Easing.OutCubic
                }

                NumberAnimation {
                    property: "revealOffset"
                    to: 0
                    duration: Theme.timings.lists
                    easing.type: Easing.OutCubic
                }

                // A rapid second click can interrupt an entering row's fade.
                NumberAnimation {
                    property: "opacity"
                    to: 1
                    duration: Theme.timings.lists
                    easing.type: Easing.OutCubic
                }
            }

            FastWheel {
                id: sensorWheel

                objectName: "sensorWheel"
                parent: sensorList
                flick: sensorList
                enabled: !sensorBar.pressed
                onScrollActivity: wheelQuiet.restart()
            }

            Timer {
                id: wheelQuiet

                interval: 160
            }

            // Defer live refreshes while scrolling so incoming samples do not disturb the gesture.
            readonly property bool browserBusy: visible && (moving || sensorBar.pressed || wheelQuiet.running)
            onBrowserBusyChanged: sensorsPage.controller.setBrowserInteracting(browserBusy)
            onVisibleChanged: if (!visible)
                sensorsPage.controller.setBrowserInteracting(false)

            ScrollBar.vertical: WideScrollBar {
                id: sensorBar

                objectName: "sensorScrollBar"
                parent: sensorList.parent
                anchors.top: sensorList.top
                anchors.bottom: sensorList.bottom
                anchors.right: parent.right
            }

            delegate: Rectangle {
                id: sensorRow

                required property var modelData
                required property int index
                required property var readingValue
                required property bool categoryCollapsed
                required property bool readingAvailable
                required property string readingReason
                property bool pooled: false
                property bool retiring: false
                property real revealOffset: 0
                enabled: !retiring
                // Pooled rows retain their bindings and may have interrupted
                // transitions. Hide them explicitly until ListView reuses them.
                visible: !pooled

                transform: Translate {
                    y: sensorRow.revealOffset
                }

                readonly property bool expanded: !modelData.header && sensorsPage.expandedId === modelData.id
                readonly property bool automaticDiagnostic: modelData.automaticDiagnostic === true
                readonly property string metadataNotice: {
                    if (modelData.header)
                        return "";
                    if (modelData.mediaControlScope !== undefined) {
                        if (!modelData.enabled && modelData.mediaControlScope > 0) {
                            const routes = [ "", qsTr("Local"), qsTr("Cloud"), qsTr("Local and Cloud") ];
                            return qsTr("With media control enabled, the player receives this value on %1 even without a sensor entity.").arg(routes[modelData.mediaControlScope]);
                        }
                        return qsTr("Local and Cloud also control where the media player receives this value. Playback commands have a separate permission.");
                    }
                    if (modelData.source === "what" && ["app_version", "app_logging_enabled", "app_normal_interval", "app_high_interval"].includes(modelData.id))
                        return qsTr("Local and Cloud control the optional sensor. Every paired home also receives this value in WHAT app status.");
                    return "";
                }
                // Measure the complete editor before starting its reveal.
                property real expansion: expanded && !pooled && detail.status === Loader.Ready ? 1 : 0
                property real cachedSpace: 0
                readonly property real editorHeight: detail.item ? detail.implicitHeight + 18 : 0
                readonly property real detailHeight: expansion * editorHeight
                // Reserve the complete editor through its opening and closing.
                // The animated height must not resize ListView's cache each frame.
                readonly property real cacheReservation: !pooled && (expanded || expansion > 0) ? editorHeight : 0

                onCacheReservationChanged: {
                    const difference = cacheReservation - cachedSpace;
                    cachedSpace = cacheReservation;
                    sensorList.editorSpace += difference;
                }

                Component.onDestruction: if (sensorList)
                    sensorList.editorSpace -= cachedSpace
                readonly property int groupDepth: Math.max(0, modelData.depth || 0)
                readonly property bool mainCategory: modelData.header && groupDepth === 0
                readonly property int treeLevel: Math.min(groupDepth + (modelData.header ? 0 : 1), 4)
                readonly property int lineHeight: modelData.header ? 32 : 30
                readonly property var liveReading: ({
                        id: modelData.id,
                        value: readingValue,
                        available: readingAvailable,
                        source: modelData.source,
                        kind: modelData.kind,
                        unit: modelData.unit
                    })
                ListView.onRemove: {
                    retiring = true;
                    if (expanded)
                        sensorsPage.expandedId = "";
                }
                ListView.onPooled: {
                    pooled = true;
                    if (expanded && sensorsPage.controller.haEntity.reading === modelData.id)
                        sensorsPage.controller.requestHaEntity({});
                    if (sensorsPage.expansionScroll.targetItem === sensorRow)
                        sensorsPage.expansionScroll.targetItem = null;
                }

                // A recycled delegate must not retain an interrupted fade or removal state.
                ListView.onReused: {
                    pooled = false;
                    retiring = false;
                    opacity = 1;
                    revealOffset = 0;
                }

                width: sensorList.width
                height: lineHeight + detailHeight
                color: expanded
                    ? Theme.selected
                    : rowHover.hovered
                    ? Theme.hover
                    : mainCategory
                    ? (categoryCollapsed ? Theme.category : Theme.categoryExpanded)
                    : modelData.header
                    ? (categoryCollapsed ? Theme.subcategory : Theme.subcategoryExpanded)
                    : index % 2
                    ? Theme.alternateRow
                    : Theme.surface
                // Only the moving reveal needs clipping. Clipping every row breaks
                // scene-graph batching across the visible list.
                clip: detail.active && expansion < 1

                Behavior on expansion {
                    enabled: !sensorRow.pooled && Theme.animationsEnabled

                    NumberAnimation {
                        duration: Theme.timings.panels
                        easing.type: Easing.OutCubic
                    }
                }

                // Keep the effect object with its recycled row. Destroying a
                // transient effect can leave Qt's layer binding holding it.
                // Only moving, visible rows allocate a render layer.
                property ExpansionBlur categoryBlur: ExpansionBlur {
                    target: rowContents
                    progress: sensorRow.opacity
                    allowed: !sensorRow.pooled && sensorList.categoryChange
                        && sensorRow.opacity > 0 && sensorRow.opacity < 1
                        && sensorRow.y + sensorRow.height >= sensorList.contentY
                        && sensorRow.y <= sensorList.contentY + sensorList.height
                }

                HoverHandler {
                    id: rowHover

                }

                TapHandler {
                    acceptedButtons: Qt.RightButton
                    enabled: !sensorRow.modelData.header && !sensorRow.modelData.controlOnly
                    onTapped: eventPoint => {
                        sensorsPage.stopScrolling();
                        // Copy the identity before the list can recycle this row.
                        iconMenu.sensorId = sensorRow.modelData.id;
                        iconMenu.sensorName = sensorRow.modelData.name;
                        const position = sensorRow.mapToItem(sensorsPage, eventPoint.position.x, eventPoint.position.y);
                        iconMenu.popup(position.x, position.y);
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: sensorRow.expanded ? Theme.outline : Theme.separator
                }

                Rectangle {
                    objectName: "sensorSelectionStrip"
                    width: sensorRow.mainCategory ? 3 : 2
                    height: parent.height
                    color: sensorRow.expanded || (sensorRow.modelData.header && !sensorRow.categoryCollapsed)
                        ? Theme.selectionAccent : Theme.accent
                    visible: sensorRow.mainCategory || sensorRow.expanded

                    Behavior on color {
                        ColorAnimation { duration: Theme.animationsEnabled ? Theme.timings.controls : 0 }
                    }
                }

                Rectangle {
                    x: 16 + Math.max(0, sensorRow.treeLevel - 1) * 18
                    width: 1
                    height: parent.height
                    color: Theme.outline
                    visible: sensorRow.treeLevel > 0
                }

                FocusScope {
                    id: rowButton

                    objectName: "expand_" + (sensorRow.modelData.id || sensorRow.modelData.category)
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: sensorRow.lineHeight
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: (sensorRow.modelData.header
                        ? "Toggle category "
                        : sensorRow.expanded
                        ? "Close controls for "
                        : "Open controls for ") + sensorRow.modelData.name
                    Accessible.onPressAction: clicked()
                    signal clicked
                    Keys.onSpacePressed: clicked()
                    Keys.onReturnPressed: clicked()
                    Keys.onEnterPressed: clicked()

                    TapHandler {
                        // A tap opens the row; a drag stays available to the list.
                        gesturePolicy: TapHandler.DragThreshold
                        onTapped: rowButton.clicked()
                    }

                    Rectangle {
                        anchors.fill: parent
                        color: "transparent"
                        border.width: rowButton.activeFocus ? 1 : 0
                        border.color: Theme.accent
                    }

                    onClicked: {
                        if (sensorRow.modelData.header) {
                            sensorsPage.foldCategory(sensorRow.modelData.category, !sensorRow.categoryCollapsed);
                        } else {
                            sensorsPage.expandedId = sensorRow.expanded ? "" : sensorRow.modelData.id;
                            if (sensorRow.expanded) {
                                sensorsPage.expansionScroll.targetItem = sensorRow;
                                sensorsPage.expansionScroll.follow();
                            }
                        }
                    }
                }

                RowLayout {
                    id: rowContents
                    height: sensorRow.lineHeight
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    Item {
                        id: rowIndentation

                        Layout.preferredWidth: 28 + sensorRow.treeLevel * 18

                        Image {
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            source: "qrc:/assets/chevron.svg"
                            sourceSize.width: 16
                            sourceSize.height: 16
                            rotation: sensorRow.modelData.header
                                ? (sensorRow.categoryCollapsed ? -90 : 0)
                                : sensorRow.expanded
                                ? 0
                                : -90
                            opacity: sensorRow.modelData.header || sensorRow.expanded ? 1 : 0.55

                            Behavior on rotation {
                                NumberAnimation {
                                    duration: Theme.animationsEnabled ? Theme.timings.controls : 0
                                }
                            }
                        }
                    }

                    Item {
                        implicitHeight: readingName.implicitHeight
                        Layout.preferredWidth: Math.max(0, columns.nameWidth - rowIndentation.width)
                        Layout.maximumWidth: Layout.preferredWidth

                        Text {
                            textFormat: Text.PlainText
                            id: readingName

                            anchors.fill: parent
                            anchors.rightMargin: accessBadge.width + 20
                            text: sensorsPage.rowName(sensorRow.modelData)
                            elide: Text.ElideRight
                            color: sensorRow.modelData.header || sensorRow.readingAvailable ? Theme.ink : Theme.muted
                            font.pixelSize: sensorRow.mainCategory ? 13 : 12
                            font.weight: sensorRow.mainCategory
                                ? Font.Bold
                                : sensorRow.modelData.header
                                ? Font.DemiBold
                                : Font.Normal
                            ToolTip.visible: rowHover.hovered && truncated
                            ToolTip.text: sensorRow.modelData.tooltip || text
                            ToolTip.delay: Theme.toolTipDelay
                        }

                        PermissionBadge {
                            id: accessBadge

                            objectName: "sensorWritability"
                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            width: columns.accessWidth
                            compact: true
                            readonly property bool writable: sensorRow.modelData.header
                                ? sensorRow.modelData.writable === true
                                : !!sensorRow.modelData.control
                            text: writable ? "Writable" : "Read Only"
                            access: writable ? PermissionBadge.Controls : PermissionBadge.Blocked
                            help: (sensorRow.modelData.header
                                ? writable
                                    ? "Contains API controls or actions, including in collapsed subcategories. Labels follow the current filters."
                                    : "The API entries matching your filters in this category only provide readings."
                                : !writable
                                    ? "This API entry only provides a reading."
                                    : sensorRow.modelData.busy
                                        ? qsTr("An update is in progress. Wait for it to finish before making another change.")
                                    : sensorRow.modelData.pending
                                        ? qsTr("Keep or restore the previous display change before making another change.")
                                    : sensorRow.readingAvailable
                                        ? "The API supports changing this value or running an action. Expand the entry to use its controls."
                                        : "The API supports this control, but it is currently unavailable. Check its device connection and control requirements.")
                                + " This describes API capability, not a permission you can change in WHAT. Home Assistant access is configured separately."
                        }
                    }

                    Item {
                        id: summary

                        objectName: "readingSummary"
                        visible: sensorRow.modelData.control !== "custom"
                        implicitHeight: 18
                        Layout.fillWidth: true
                        Layout.preferredWidth: 150
                        Layout.minimumWidth: 150
                        readonly property var parts: {
                            const row = sensorRow.modelData;
                            if (row.header && row.sharingCounts && row.sharingCounts.actions) {
                                const format = summary.width >= 210
                                    ? qsTr("%1/%2 readings shared · %3 actions")
                                    : qsTr("%1/%2 readings · %3 actions");
                                return {value: format.arg(row.selected).arg(row.total).arg(row.sharingCounts.actions), unit: ""};
                            }
                            if (row.header)
                                return {
                                    value: row.controlOnly ? "Controls" : row.selected + " / " + row.total + " shared",
                                    unit: ""
                                };
                            if (row.control) {
                                const label = sensorsPage.controlSummary(row, sensorRow.readingValue, sensorRow.readingAvailable);
                                if (label !== null)
                                    return {value: label, unit: ""};
                            }
                            return sensorsPage.humanValue(sensorRow.liveReading)
                                || sensorsPage.showValue(sensorRow.liveReading);
                        }

                        Text {
                            textFormat: Text.PlainText
                            id: valueLabel
                            objectName: "readingDisplayValue"

                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, Math.max(0, summary.width - (unitLabel.visible
                                ? unitLabel.width + 4
                                : 0) - 12))
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontCaption
                            font.family: sensorRow.modelData.header ? "Segoe UI" : "Consolas"
                            color: sensorRow.modelData.header
                                ? Theme.muted
                                : sensorRow.readingAvailable
                                ? Theme.accent
                                : Theme.muted
                            text: summary.parts.value
                        }

                        Text {
                            textFormat: Text.PlainText
                            id: unitLabel

                            anchors.verticalCenter: parent.verticalCenter
                            x: valueLabel.width + 4
                            visible: text.length > 0
                            width: Math.min(implicitWidth, 150, summary.width / 2)
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontCaption
                            color: Theme.muted
                            text: summary.parts.unit
                        }
                    }

                    Caption {
                        objectName: "automaticDiagnosticLabel"
                        visible: sensorRow.automaticDiagnostic
                        Layout.preferredWidth: 132
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Always shared")
                        Accessible.name: qsTr("Always shared with paired homes as a WHAT diagnostic")
                    }

                    Repeater {
                        // These bits are shared with C++: local, cloud and fast publishing.
                        model: [1, 2, 4]

                        OptionCheckBox {
                            required property int modelData
                            objectName: "sharing_" + modelData
                            checkedColor: modelData === 2 ? Theme.warning
                                : modelData === 1 ? Theme.permissionReading : Theme.accent
                            Layout.preferredWidth: 44
                            implicitHeight: 26
                            visible: !sensorRow.modelData.controlOnly && !sensorRow.automaticDiagnostic
                            readonly property var row: sensorRow.modelData
                            readonly property int selectedCount: row.header
                                ? ((row.sharingCounts || {})[modelData === 4 ? "high" : String(modelData)] || 0)
                                : modelData === 4
                                ? (row.highFrequency ? 1 : 0)
                                : (row.shareScope & modelData ? 1 : 0)
                            text: ""
                            indicatorCentered: true
                            checkState: selectedCount === 0
                                ? Qt.Unchecked
                                : row.header
                                && selectedCount < row.total
                                ? Qt.PartiallyChecked
                                : Qt.Checked
                            nextCheckState: function () {
                                return checkState === Qt.Checked ? Qt.Unchecked : Qt.Checked;
                            }

                            ToolTip.text: (modelData === 1
                                ? "Share over local connections"
                                : modelData === 2
                                ? "Share over cloud connections"
                                : sensorsPage.publishingHelp) + (row.header
                                ? ". Applies to readings in this category. Action permissions are unchanged."
                                : ".") + (sensorRow.metadataNotice ? " " + sensorRow.metadataNotice : "")
                            Accessible.name: row.name + ": " + (modelData === 1
                                ? "Local"
                                : modelData === 2
                                ? "Cloud"
                                : "Fast Updates")

                            onClicked: {
                                if (row.header)
                                    sensorsPage.controller.setCategoryPublishing(row.category, modelData, checked);
                                else
                                    sensorsPage.controller.setSensorSharing(row.id, modelData, checked);
                                sensorsPage.stopScrolling();
                            }
                        }
                    }

                    Item {
                        visible: sensorRow.modelData.controlOnly === true
                        Layout.fillWidth: sensorRow.modelData.control === "custom"
                        Layout.preferredWidth: sensorRow.modelData.control === "custom" ? 260 : 132
                        Layout.minimumWidth: Layout.preferredWidth
                        Layout.preferredHeight: 24
                        Loader {
                            // Centre the badges in the 44 px Local and Cloud columns. Actions have no Fast setting.
                            anchors.left: parent.left
                            anchors.leftMargin: 2
                            anchors.verticalCenter: parent.verticalCenter
                            active: sensorRow.modelData.controlOnly === true && !sensorRow.modelData.header
                                    && sensorRow.modelData.control !== "custom" && !sensorRow.modelData.localOnly
                            sourceComponent: BrowserControlAccess {
                                row: sensorRow.modelData
                            }
                        }
                        Loader {
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            active: sensorRow.modelData.controlOnly === true && sensorRow.modelData.source === "custom"
                            sourceComponent: PermissionBadges {
                                objectName: "savedCommandAccessBadge"
                                showRunAccess: true
                                runAllowed: sensorRow.modelData.haAllowed === true
                                localAllowed: runAllowed
                                cloudAllowed: sensorRow.modelData.cloudAllowed === true
                                runHelp: sensorRow.modelData.haAllowed
                                    ? "Home Assistant may trigger this saved command. Cloud execution also needs the command and module cloud permissions. Its script is edited on this PC."
                                    : "Home Assistant execution is blocked. Open Commands to inspect this command's permissions. Local runs keep their separate enabled setting."
                            }
                        }
                    }

                    OptionCheckBox {
                        Layout.preferredWidth: 44
                        implicitHeight: 26
                        checked: sensorRow.modelData.favourite === true
                        text: ""
                        indicatorCentered: true
                        indicatorVisible: !sensorRow.modelData.header
                        enabled: !sensorRow.modelData.header
                        Accessible.name: sensorRow.modelData.name + ": Favourite"
                        ToolTip.text: "Add or remove this reading from favourites. Sharing is unchanged."

                        onClicked: {
                            sensorsPage.controller.setFavourite(sensorRow.modelData.id, checked);
                            sensorsPage.stopScrolling();
                        }
                    }
                }

                // Expansion owns the editor lifetime. Depending on height here would
                // create a cycle through the loaded item's implicit height.
                Loader {
                    id: detail

                    objectName: "sensorDetailLoader"
                    x: rowIndentation.width
                    y: sensorRow.lineHeight + 7
                    width: parent.width - x - 16
                    active: !sensorRow.pooled && (sensorRow.expanded || sensorRow.expansion > 0)
                    asynchronous: true
                    visible: active

                    sourceComponent: ColumnLayout {
                        id: sensorDetails

                        property ExpansionBlur expansionBlur: ExpansionBlur {
                            target: sensorDetails
                            progress: sensorRow.expansion
                        }
                        spacing: 7

                        HaEntityDetails {
                            Layout.fillWidth: true
                            controller: sensorsPage.controller
                            visible: sensorRow.modelData.localOnly !== true
                            row: sensorRow.modelData.localOnly ? ({}) : sensorRow.modelData
                            active: sensorRow.expanded && !sensorRow.pooled && !sensorRow.retiring && sensorsPage.readingsActive
                        }

                        RowLayout {
                            visible: sensorRow.modelData.source === "custom"
                            Layout.fillWidth: true
                            BrowserButton {
                                text: sensorRow.modelData.controlOnly ? "Edit Saved Command" : "Edit Sensor"
                                help: "Edit this local definition. Existing entity IDs are kept."
                                onClicked: sensorsPage.customEditRequested(sensorRow.modelData.id)
                            }
                        }

                        Loader {
                            active: sensorRow.modelData.id.indexOf("win_opt_audio_levels_") === 0
                            visible: active
                            Layout.fillWidth: true
                            sourceComponent: BrowserAudioMeter {
                                source: sensorsPage.controller.optionalWindows
                                readingId: sensorRow.modelData.id
                                active: sensorRow.expanded && !sensorRow.pooled && !sensorRow.retiring && sensorsPage.readingsActive
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: sensorRow.automaticDiagnostic
                                ? qsTr("WHAT sends this diagnostic to every paired home over the active connection. Sharing filters and Fast updates do not affect it.")
                                : sensorRow.metadataNotice
                            visible: text.length > 0
                            color: Theme.muted
                            font.pixelSize: Theme.fontCaption
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                        }

                        BrowserButton {
                            objectName: "unshareMediaControl"
                            visible: !sensorRow.modelData.enabled && sensorRow.modelData.mediaControlScope > 0
                            text: qsTr("Stop Sharing with Player")
                            help: qsTr("Hide this value from media controls on both routes. Select Local or Cloud to share it again.")
                            onClicked: sensorsPage.controller.setSensorEnabled(sensorRow.modelData.id, false)
                        }

                        // The collapsed command row already shows this exact group.
                        PermissionBadges {
                            objectName: "readingAccessBadge"
                            visible: !sensorRow.modelData.controlOnly && !sensorRow.automaticDiagnostic
                            localAllowed: (sensorRow.modelData.shareScope & 1) !== 0
                            cloudAllowed: (sensorRow.modelData.shareScope & 2) !== 0
                        }

                        Loader {
                            Layout.fillWidth: true
                            active: sensorRow.modelData.kind === "number" && !sensorRow.modelData.controlOnly
                                && !sensorRow.automaticDiagnostic
                            visible: active
                            sourceComponent: SensorDeliveryEditor {
                                controller: sensorsPage.controller
                                readingId: sensorRow.modelData.id || ""
                                unit: sensorRow.modelData.unit || ""
                                fast: sensorRow.modelData.highFrequency === true
                                onOpened: {
                                    sensorsPage.expansionScroll.targetItem = sensorRow;
                                    sensorsPage.expansionScroll.follow();
                                }
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: {
                                const description = sensorRow.readingReason || sensorRow.modelData.tooltip || "";
                                return description.split("\n").filter(line => line.trim() !== sensorRow.modelData.name).join("\n");
                            }

                            visible: text.length > 0
                            color: Theme.muted
                            font.pixelSize: Theme.fontCaption
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                        }

                        Loader {
                            active: !!sensorRow.modelData.control
                            visible: active
                            Layout.fillWidth: true

                            sourceComponent: BrowserDeviceControls {
                                controller: sensorsPage.controller
                                modelData: sensorRow.modelData
                                onColourSubmitted: (id, colour) => sensorsPage.pendingColours[id] = colour
                            }
                        }

                        TextEdit {
                            textFormat: TextEdit.PlainText
                            Layout.fillWidth: true
                            text: sensorRow.modelData.id || ""
                            readOnly: true
                            selectByMouse: true
                            color: Theme.muted
                            font.pixelSize: Theme.fontLabel
                            font.family: "Consolas"
                            wrapMode: TextEdit.WrapAnywhere
                            topPadding: 8
                        }
                    }
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 24)
                visible: sensorList.count === 0 && !sensorsPage.listLoading
                Text {
                    textFormat: Text.PlainText
                    objectName: "sensorEmptyMessage"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: "No WHAT Windows readings match these filters."
                    color: Theme.muted
                    font.pixelSize: Theme.fontCaption
                }
                BrowserButton {
                    objectName: "searchHomeAssistantInstead"
                    Layout.alignment: Qt.AlignHCenter
                    visible: search.text.trim().length > 0
                    text: "Search Home Assistant"
                    onClicked: origin.currentIndex = 1
                }
            }
        }

        ColumnLayout {
            objectName: "sensorLoading"
            anchors.centerIn: parent
            visible: sensorList.count === 0 && sensorsPage.listLoading

            BusyIndicator {
                objectName: "sensorLoadingSpinner"
                Layout.alignment: Qt.AlignHCenter
                palette.dark: Theme.accent
                running: visible && Theme.animationsEnabled
                visible: Theme.animationsEnabled
            }

            Text {
                textFormat: Text.PlainText
                text: "Loading Sensors…"
                color: Theme.muted
                font.pixelSize: Theme.fontCaption
            }
        }
    }

    RowLayout {
        visible: !sensorsPage.browsingHomeAssistant
        Layout.fillWidth: true

        Text {
            textFormat: Text.PlainText
            text: sensorsPage.status.selected + (sensorsPage.status.sharingLimitNotice ? " selected" : " shared")
            color: Theme.accent
            font.pixelSize: Theme.fontSmall
        }

        Text {
            textFormat: Text.PlainText
            text: sensorsPage.width >= 700 ? "Click a row to reveal its controls" : ""
            color: Theme.muted
            font.pixelSize: Theme.fontSmall
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
        }
        BrowserButton {
            objectName: "addCustomSensor"
            text: "Add Custom Sensor"
            help: "Choose what to monitor, test its reading and save it."
            onClicked: sensorsPage.customSensorRequested()
        }
        BrowserButton {
            text: "Manage Custom Sensors"
            subtle: true
            help: "Edit or remove custom definitions, including disabled sensors."
            onClicked: sensorsPage.customLibraryRequested()
        }
    }

    Caption {
        Layout.fillWidth: true
        visible: !sensorsPage.browsingHomeAssistant && text.length > 0
        text: sensorsPage.status.sharingLimitNotice || ""
        wrapMode: Text.Wrap
    }

    Text {
        textFormat: Text.PlainText
        objectName: "beacnCommandResult"
        text: sensorsPage.controller.beacn.last_command || ""
        visible: !sensorsPage.browsingHomeAssistant && sensorsPage.controller.beacn.enabled === true && text.length > 0
        color: Theme.muted
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
    }

    Loader {
        objectName: "haSensorBrowserLoader"
        Layout.fillWidth: true
        Layout.fillHeight: true
        active: sensorsPage.active && sensorsPage.visible && sensorsPage.browsingHomeAssistant
        visible: active
        sourceComponent: HaEntityBrowser {
            desktop: sensorsPage.controller.desktop
            searchText: search.text
        }
    }

    component Caption: Text {
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: Theme.fontBadge
        font.letterSpacing: 0.7
    }
}
