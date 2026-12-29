pragma ComponentBehavior: Bound
import QtQuick
import ".."
import "Graph.js" as Graph

DetailView {
    id: series
    required property var chart
    required property int index
    required property var modelData
    readonly property var host: chart.tile
    readonly property var source: host?.sourceBinding || ({})
    readonly property bool sameEntity: source.entityId === modelData.entity
    // A local WHAT reading can supply the state, but attributes must be
    // requested from HA even when a series points to that same entity.
    readonly property bool primary: sameEntity && (!modelData.attribute || !!source.attribute)
    readonly property bool watching: !!host?.activeOnBoard && !!source.installationId && !!modelData.entity
    readonly property var reading: primary ? host?.displayRow || ({}) : secondary.row
    readonly property bool accessible: primary ? !!host?.historyAccessible
        : secondary.online && !!reading.domain && (reading.available !== false
            || ["sensor","number","input_number","counter"].includes(reading.domain))
    readonly property string title: modelData.name || reading.name || modelData.entity || qsTr("Reference")
    readonly property string unit: modelData.unit || (!modelData.attribute && reading.unit) || ""
    // An offline PC sample has already been matched to this installation by
    // the bridge. It grants neither remote attributes nor recorder access.
    readonly property bool liveReady: ready || (watching && !modelData.attribute && reading.local === true)
    readonly property var liveValue: modelData.fixed ?? (liveReady && reading.available !== false
        ? (modelData.attribute ? reading.attributes?.[modelData.attribute] : reading.state) : null)
    readonly property string recordedUnit: modelData.attribute ? "" : reading.unit || ""
    readonly property bool temperatureDelta: !modelData.attribute && reading.attributes?.device_class === "temperature_delta"
    readonly property bool onRight: !!modelData.secondary && chart.placement?.[index]?.key === "secondary"
    readonly property var displaySpec: onRight ? modelData.secondary : modelData
    readonly property bool rightMap: onRight && modelData.map !== modelData.secondary.map && !chart.options.period
    readonly property var value: Graph.numeric(liveValue, displaySpec,
        modelData.fixed !== null ? displaySpec.unit : recordedUnit, temperatureDelta)
    readonly property var liveChange: ({time: Date.now(), key: graphKey, value: liveValue, unit: recordedUnit,
        temperature_delta: temperatureDelta})
    readonly property string graphKey: JSON.stringify([identity, modelData.attribute, ready])
    readonly property bool hasRecording: !!detailData?.points?.length
    readonly property bool needsHistory: modelData.visible && modelData.fixed === null && !modelData.fixedValue
    readonly property bool waitingForWatch: !primary && secondary.limitReached
    readonly property string historyProblem: {
        if (!needsHistory || !chart.options.period) return "";
        if (modelData.attribute || !modelData.entity.startsWith("sensor."))
            return qsTr("Use a sensor state for statistics or select raw history of up to 24 hours.");
        if (chart.options.period === "5minute" && chart.options.hours > 744)
            return qsTr("Choose hourly or coarser statistics for more than 31 days.");
        return "";
    }
    property var recent: []
    property bool changed: false
    property string historyUnit: ""
    property bool historyDelta: false

    visible: false
    showStatus: false
    kind: "history"
    intervalMs: chart.options.refresh
    fetchDetails: needsHistory && !historyProblem
    autoRefresh: fetchDetails
    detailOptions: Graph.query(chart.options, rightMap ? modelData.secondary : modelData)
    onDetailOptionsChanged: reset()
    onGraphKeyChanged: {
        historyUnit = "";
        historyDelta = false;
        if (recent.length) recent = [];
        changed = ready;
    }
    onLiveChangeChanged: if (ready) changed = true
    onDetailDataChanged: {
        const end = Graph.timestamp(detailData?.end);
        if (recent.length) recent = Number.isFinite(end) ? recent.filter(p => p.time > end) : [];
        // An unavailable sensor may have a unit only in the recorder. Keep
        // that metadata across a change of map, never across identities.
        const saved = Graph.lastScale(detailData?.points);
        if (saved) {
            historyUnit = saved.unit;
            historyDelta = saved.temperatureDelta;
        }
    }
    function capture() {
        if (!changed || !ready || !needsHistory || chart.options.period) return false;
        changed = false;
        const point = liveChange;
        if (point.time <= Graph.timestamp(detailData?.end)) return false;
        const previous = recent[recent.length - 1];
        if (previous && previous.value === point.value && previous.unit === point.unit
                && previous.temperature_delta === point.temperature_delta) return false;
        // The chart publishes the completed batch once after all series
        // are sampled. Resets above replace the array immediately.
        if (recent.length >= 120) recent.shift();
        recent.push(point);
        return true;
    }

    EntitySubscription {
        id: secondary
        bridge: series.host?.bridge ?? null
        binding: ({installationId:series.source.installationId || "", entityId:series.modelData.entity,
                   registryId:series.sameEntity ? series.source.registryId || "" : "",
                   attribute:series.modelData.attribute})
        watching: series.watching && !series.primary
    }
    // DetailView owns cancellation, offline transitions and identity changes.
    // Every extra series uses the same selected installation and its own grant.
    tile: QtObject {
        readonly property var bridge: series.host?.bridge ?? null
        readonly property bool activeOnBoard: series.watching
        readonly property var displayRow: series.reading
        readonly property var sourceBinding: series.primary ? series.source : secondary.binding
        readonly property bool historyAccessible: series.accessible
    }
}
