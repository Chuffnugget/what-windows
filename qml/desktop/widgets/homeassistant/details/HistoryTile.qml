import QtQuick
import QtQuick.Layouts
import ".."
import "../Bindings.js" as Bindings
import "../../../controls"

DetailView {
    id: chart
    property bool showReading: true
    kind: "history"
    readonly property var history: makeSeries(detailData.points || [])
    readonly property double windowEnd: timestamp(detailData.end, Date.now())
    readonly property double windowStart: timestamp(detailData.start, windowEnd - 3600000)
    // A new chart has no dates until its first reply. Qt's fallback parser
    // for an empty string can stall a frame when several charts scroll in.
    function timestamp(value, fallback = NaN) {
        if (!value) return fallback;
        const time = Date.parse(value);
        return Number.isFinite(time) ? time : fallback;
    }
    function makeSeries(records) {
        const segments = [], extents = new Map();
        let series = null;
        for (const p of records) {
            const x = timestamp(p?.time);
            if (!Number.isFinite(x)) {
                series = null;
                continue;
            }
            const raw = typeof p.value === "string" && p.value.trim() ? Number(p.value) : p.value;
            if (!Number.isFinite(raw)) {
                series = null;
                continue;
            }
            const unit = p.unit || "";
            const temperature = ["°C", "°F", "K"].includes(unit);
            const difference = p.temperature_delta === true;
            const scale = temperature ? (difference ? "Δ°C" : "°C") : unit;
            const y = unit === "°F" ? (raw - (difference ? 0 : 32)) * 5 / 9
                : unit === "K" && !difference ? raw - 273.15 : raw;
            const point = {x, y, raw, unit, scale};
            if (!series || p.break_before || series[0].scale !== scale) {
                series = [];
                segments.push(series);
            }
            series.push(point);
            const range = extents.get(scale);
            if (range) {
                range.min = Math.min(range.min, y);
                range.max = Math.max(range.max, y);
            } else extents.set(scale, {min: y, max: y});
        }
        return {segments, extents};
    }
    readonly property string rangeLabel: {
        if (history.extents.size !== 1) return "";
        const [unit, range] = history.extents.entries().next().value;
        const digits = tile?.widgetSettings?.decimals;
        const minimum = Bindings.readable(range.min, digits);
        const maximum = Bindings.readable(range.max, digits);
        return (minimum === maximum ? minimum : minimum + " – " + maximum) + (unit ? " " + unit : "");
    }
    onHistoryChanged: plot.requestPaint()
    onWindowStartChanged: plot.requestPaint()
    onWindowEndChanged: plot.requestPaint()
    RowLayout {
        Layout.fillWidth: true
        visible: chart.showReading
        ReadingLabel { Layout.fillWidth: true; text: chart.tile?.hasReading ? chart.tile.valueText : "—" }
        PanelLabel {
            text: chart.width >= 300 && chart.rangeLabel ? chart.rangeLabel + "   ·   " + qsTr("Last hour") : qsTr("Last hour")
            font.pixelSize: Theme.fontCaption
            Layout.maximumWidth: chart.width * 0.53
            maximumLineCount: 1
            elide: Text.ElideRight
        }
    }
    Canvas {
        id: plot
        objectName: "historyPlot"
        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("Last hour · %1").arg(chart.rangeLabel)
        Layout.fillWidth: true
        Layout.fillHeight: true
        implicitHeight: 46
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        readonly property color stroke: Theme.widgetIconColor(chart.tile?.widgetSettings)
        readonly property color gridInk: Theme.separator
        onGridInkChanged: requestPaint()
        onStrokeChanged: requestPaint()
        function plotX(p) {
            return (p.x - chart.windowStart) / Math.max(1, chart.windowEnd - chart.windowStart) * width;
        }
        function plotY(p) {
            const range = chart.history.extents.get(p.scale);
            return range.max === range.min ? height / 2
                : 2 + (range.max - p.y) / (range.max - range.min) * Math.max(0, height - 4);
        }
        function nearest(x) {
            if (!width) return null;
            let best = null, distance = Infinity;
            for (const series of chart.history.segments) {
                if (x < plotX(series[0]) - 5 || x > plotX(series[series.length - 1]) + 5) continue;
                for (const point of series) {
                    const delta = Math.abs(plotX(point) - x);
                    if (delta <= distance) { best = point; distance = delta; }
                }
            }
            return best;
        }
        onPaint: {
            const ctx = getContext("2d"), segments = chart.history.segments;
            ctx.clearRect(0,0,width,height);
            if (!segments.length) return;
            ctx.strokeStyle = gridInk; ctx.lineWidth = 1; ctx.beginPath();
            for (const y of [0.25,0.5,0.75]) { ctx.moveTo(0, y * height); ctx.lineTo(width, y * height); }
            ctx.stroke();
            ctx.strokeStyle = stroke; ctx.fillStyle = stroke; ctx.lineWidth = 2; ctx.lineJoin = "round"; ctx.beginPath();
            for (const series of segments) {
                const first = series[0], last = series[series.length - 1];
                ctx.beginPath();
                if (series.length === 1) {
                    ctx.arc(plotX(first),plotY(first),2,0,2*Math.PI); ctx.fill(); continue;
                }
                ctx.moveTo(plotX(first), plotY(first));
                for (let i = 1; i < series.length; ++i)
                    ctx.lineTo(plotX(series[i]), plotY(series[i]));
                ctx.stroke();
                ctx.lineTo(plotX(last),height); ctx.lineTo(plotX(first),height); ctx.closePath();
                ctx.globalAlpha = 0.1; ctx.fill(); ctx.globalAlpha = 1;
            }
        }
        HoverHandler { id: hover }
        Item {
            id: preview
            anchors.fill: parent
            clip: true
            readonly property var sample: hover.hovered ? plot.nearest(hover.point.position.x) : null
            readonly property real sampleX: sample ? plot.plotX(sample) : 0
            readonly property real sampleY: sample ? plot.plotY(sample) : 0
            visible: !!sample
            Rectangle {
                width: 1; height: parent.height
                x: Math.min(parent.width - width, preview.sampleX)
                color: plot.stroke
                opacity: 0.5
            }
            Rectangle {
                width: 7; height: width; radius: width / 2
                x: preview.sampleX - radius; y: preview.sampleY - radius
                color: plot.stroke
                border.color: Theme.surface
            }
            Rectangle {
                id: bubble
                width: Math.min(parent.width, label.implicitWidth + 2 * Theme.spaceS)
                height: label.implicitHeight + 2 * Theme.spaceXs
                x: Math.max(0, Math.min(parent.width - width,
                    preview.sampleX + Theme.spaceS + width <= parent.width
                        ? preview.sampleX + Theme.spaceS : preview.sampleX - width - Theme.spaceS))
                y: preview.sampleY >= height + Theme.spaceXs ? preview.sampleY - height - Theme.spaceXs
                    : Math.max(0, Math.min(parent.height - height, preview.sampleY + Theme.spaceXs))
                radius: Theme.cornerRadius
                color: Theme.surface
                border.color: Theme.outlineStrong
                PanelLabel {
                    id: label
                    objectName: "historyHoverLabel"
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spaceS
                    anchors.rightMargin: Theme.spaceS
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    color: Theme.ink
                    text: preview.sample ? [Bindings.readable(preview.sample.raw, chart.tile?.widgetSettings?.decimals),
                                            preview.sample.unit].filter(v => v !== "").join(" ")
                          + " · " + Qt.formatTime(new Date(preview.sample.x), "hh:mm:ss") : ""
                }
            }
        }
        PanelLabel {
            anchors.centerIn: parent
            visible: chart.ready && !chart.pending && !chart.message && !chart.history.segments.length
            text: qsTr("No recorded history")
        }
    }
}
