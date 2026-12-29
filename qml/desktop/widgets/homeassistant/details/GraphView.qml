pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import ".."
import "../Bindings.js" as Bindings
import "../../../controls"
import "Graph.js" as Graph

ColumnLayout {
    id: historyView
    objectName: "combinedHistory"
    property var tile: null
    readonly property var settings: tile?.widgetSettings || ({})
    readonly property var options: tile?.inCard && settings.graphOptions ? settings.graphOptions
        : Graph.configuration(settings.graph, tile?.inCard ? "" : tile?.sourceBinding?.entityId || "",
            String(Theme.widgetIconColor(settings)), settings.decimals)
    readonly property var sources: feeds.readyItems
    readonly property var placement: Graph.assignAxes(options, sources.map(s => ({
        unit: s.unit || s.historyUnit, temperatureDelta: s.temperatureDelta || s.historyDelta
    })))
    property int sampleRevision: 0
    readonly property var emptyGeometry: ({start: 0, end: 0, axes: [], lines: [], hasData: false, incomplete: false})
    readonly property var geometry: {
        // Prepared neighbouring pages stay visible behind the viewport clip.
        // Retire their static lines too, even when no live feed changes.
        if (tile?.activeOnBoard === false) return emptyGeometry;
        // All live series advance in one timer tick. Recorder replies,
        // identity changes and permission withdrawal still update directly.
        const revision = sampleRevision;
        // Rebinding an empty chart can change its unit, access and identity
        // in the same click. Wait for content before building axes. A fixed
        // line or even an empty recorder reply can carry useful metadata.
        if (!sources.some(s => s.modelData.fixed !== null || s.modelData.fixedValue
                || (s.ready && (s.detailData !== s.emptyData || s.recent.length))))
            return emptyGeometry;
        return Graph.layout(options, sources.map(s => ({
            data: s.ready ? s.detailData : null, live: s.ready ? s.recent : [],
            value: s.liveReady && s.modelData.fixedValue ? s.liveValue : undefined,
            recordedUnit: s.recordedUnit, temperatureDelta: s.temperatureDelta
        })), Date.now(), placement);
    }
    readonly property var stateFeeds: sources.filter(s => s.modelData.showState)
    readonly property var legends: sources.filter(s => s.modelData.legend)
    readonly property bool loading: sources.some(s => !!s.pending)
    // A sample changes geometry on every tick. Only recompute the message
    // when its status changes, or when a source reports a different error.
    readonly property bool incomplete: geometry.incomplete
    readonly property string notice: {
        const waiting = sources.find(s => s.waitingForWatch);
        if (waiting) return qsTr("%1 · Live subscriptions full. Waiting for a free slot.").arg(waiting.title);
        if (options.requested > options.rows.length) return qsTr("Showing the first %1 series.").arg(options.rows.length);
        if (incomplete) return qsTr("Update the WHAT integration for this history range, attribute or statistic.");
        const failed = sources.find(s => !!s.historyProblem || !!s.message);
        if (failed) return failed.title + " · " + (failed.historyProblem || failed.message);
        return "";
    }
    readonly property string period: options.hours >= 24 && options.hours % 24 === 0
        ? qsTr("%1 d").arg(options.hours / 24) : options.hours < 1 ? qsTr("%1 min").arg(Math.round(options.hours * 60))
        : qsTr("%1 h").arg(options.hours)

    spacing: Theme.spaceXs
    function reading(feed, formatted = false) {
        const mode = feed.modelData.stateMode;
        const line = mode === "last" || mode === "overall" ? geometry.lines.find(l => l.index === feed.index) : null;
        const recorded = mode === "last" ? line?.stats.last : line?.stats.mean;
        const value = recorded ?? feed.value;
        if (!formatted) return value;
        const unit = feed.modelData.unitLabel || (recorded === null || recorded === undefined ? feed.unit : line.unit);
        return Bindings.readable(value, feed.modelData.decimals, feed.reading)
            + (unit && value !== null ? " " + unit : "");
    }

    ReadyRepeater {
        id: feeds
        model: historyView.options.rows
        delegate: GraphSeries { chart: historyView }
    }
    function captureSeries() {
        let changed = false;
        for (const source of sources)
            if (source.capture()) changed = true;
        if (changed) ++sampleRevision;
    }
    Timer {
        interval: historyView.options.interval
        running: historyView.visible && !!historyView.tile?.activeOnBoard && historyView.options.graph
            && !historyView.options.period && historyView.sources.some(s => s.needsHistory)
        repeat: true
        onTriggered: historyView.captureSeries()
    }
    RowLayout {
        visible: historyView.stateFeeds.length > 0
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        spacing: Theme.spaceS
        Repeater {
            model: historyView.stateFeeds
            delegate: ColumnLayout {
                id: reading
                required property var modelData
                readonly property var displayedValue: historyView.reading(modelData)
                readonly property color ink: Graph.colourAt(modelData.modelData, displayedValue)
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                spacing: 1
                PanelLabel {
                    visible: historyView.stateFeeds.length > 1 && !reading.modelData.modelData.legend
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    font.pixelSize: Theme.fontCaption
                    text: reading.modelData.title
                    color: reading.ink
                    maximumLineCount: 1
                    elide: Text.ElideRight
                }
                PanelLabel {
                    id: stateLabel
                    objectName: "graphState-" + reading.modelData.index
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: historyView.reading(reading.modelData, true)
                    Accessible.name: reading.modelData.title + " " + text
                    color: (reading.modelData.modelData.stateColor ?? historyView.stateFeeds.length > 1) ? reading.ink : Theme.ink
                    font.pixelSize: Math.max(12, Math.round((historyView.stateFeeds.length > 1 ? Theme.fontHeading : Theme.fontReading) * historyView.options.fontScale))
                    font.weight: Font.DemiBold
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 11
                    maximumLineCount: 1
                    elide: Text.ElideRight
                    horizontalAlignment: historyView.options.card.align_state === "right" ? Text.AlignRight
                        : historyView.options.card.align_state === "center" ? Text.AlignHCenter : Text.AlignLeft
                    // Keep the swatch beside the fitted text, including centred
                    // and right-aligned readings. Prioritise the number on narrow cards.
                    leftPadding: reading.modelData.modelData.showIndicator && width >= 44
                        && Number.isFinite(reading.displayedValue) ? 10 + Theme.spaceXs : 0
                    Rectangle {
                        objectName: "graphIndicator-" + reading.modelData.index
                        visible: stateLabel.leftPadding > 0
                        width: 10
                        height: width
                        anchors.verticalCenter: parent.verticalCenter
                        x: {
                            if (!visible || stateLabel.effectiveHorizontalAlignment === Text.AlignLeft) return 0;
                            const spare = Math.max(0, stateLabel.width - stateLabel.leftPadding - stateLabel.contentWidth);
                            return Math.round(stateLabel.effectiveHorizontalAlignment === Text.AlignRight ? spare : spare / 2);
                        }
                        color: visible ? reading.ink : "transparent"
                    }
                }
            }
        }
        PanelLabel {
            visible: historyView.stateFeeds.length === 1 && historyView.width > 175
            color: Theme.muted
            font.pixelSize: Theme.fontCaption
            text: historyView.period
        }
    }
    GraphPlot {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 0
        Layout.minimumHeight: 20
        visible: historyView.options.graph
        chart: historyView

        // A threaded paint already in flight can still contain an old
        // series after its data is withdrawn. Retire the old pixels and
        // cancel the job before rendering the remaining series.
        readonly property var grants: historyView.sources.map(s => ({
            key: s.graphKey, live: s.liveReady, recorded: s.hasRecording
        }))
        property var previous: []
        onGrantsChanged: {
            const old = previous;
            previous = grants;
            if (!old?.length) return;
            const withdrawn = old.some((row, i) => (row.live || row.recorded)
                && (grants[i]?.key !== row.key || (row.live && !grants[i]?.live)
                    || (row.recorded && !grants[i]?.recorded)));
            if (withdrawn) retireReadings();
        }
    }
    GridLayout {
        visible: historyView.legends.length > 0
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        columns: Math.max(1, Math.min(historyView.legends.length, Math.floor(historyView.width / 110)))
        columnSpacing: Theme.spaceS
        rowSpacing: 3
        Repeater {
            model: historyView.legends
            delegate: RowLayout {
                id: key
                required property var modelData
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                spacing: Theme.spaceXs
                Rectangle {
                    implicitWidth: 10
                    implicitHeight: 4
                    radius: 2
                    color: Graph.colourAt(key.modelData.modelData, key.modelData.value)
                }
                PanelLabel {
                    objectName: "graphLegend-" + key.modelData.index
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    font.pixelSize: Theme.fontCaption
                    text: key.modelData.title + (key.modelData.modelData.legendValue ? "  " + historyView.reading(key.modelData, true) : "")
                    color: Theme.secondary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }
            }
        }
    }
    PanelLabel {
        visible: !!text
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        maximumLineCount: 1
        elide: Text.ElideRight
        font.pixelSize: Theme.fontCaption
        color: historyView.notice ? Theme.warning : Theme.secondary
        text: {
            if (historyView.notice) return historyView.notice;
            if (!historyView.options.showStats) return "";
            const line = historyView.geometry.lines[0];
            if (!line || !Number.isFinite(line.stats.last)) return "";
            const unit = line.unit && !historyView.options.hideUnit ? " " + line.unit : "";
            const f = v => Bindings.readable(v, line.spec.decimals) + unit;
            return [historyView.options.show.extrema ? qsTr("Min %1   Max %2").arg(f(line.stats.minimum)).arg(f(line.stats.maximum)) : "",
                historyView.options.show.average ? qsTr("Avg %1").arg(f(line.stats.mean)) : ""].filter(Boolean).join("   ");
        }
    }
}
