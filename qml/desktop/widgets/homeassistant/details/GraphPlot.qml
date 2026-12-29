pragma ComponentBehavior: Bound
import QtQuick
import WHAT.Desktop
import ".."
import "../Bindings.js" as Bindings
import "../../../controls"
import "Graph.js" as Graph

Item {
    id: graph
    required property var chart
    readonly property var model: chart.geometry
    readonly property var config: chart.options
    readonly property bool hover: pointer.hovered
    readonly property int gutter: Math.min(66, Math.round(width * .18))
    readonly property var leftScale: model.axes.find(a => a.key === "primary")
        || model.axes.find(a => a.key !== "secondary")
    readonly property var rightScale: model.axes.find(a => a.key === "secondary")
        || model.axes.find(a => a.id !== leftScale?.id)

    function readingsAt(stamp) {
        const span = model.end - model.start;
        const format = (config.hours > 24 ? "d MMM " : "") + (config.card.hour24 === false ? "h:mm:ss AP" : "hh:mm:ss");
        const readings = [];
        for (const line of model.lines) {
            const reference = line.spec.fixed !== null || line.spec.fixedValue;
            const step = Graph.stepMs(line, config, model);
            const point = reference ? line.segments[0]?.[0]
                : Graph.nearest(line, stamp, Math.max(6 * span / Math.max(1,plot.width), step / 2),
                    line.stat && line.spec.bar ? step : 0);
            if (!point) continue;
            const name = chart.sources[line.index]?.title || "";
            const when = reference ? qsTr("Fixed") : Qt.formatDateTime(new Date(point.time), format);
            readings.push(when + "   " + name + (line.stat ? " " + line.stat : "") + "   "
                + Bindings.readable(point.raw, line.spec.decimals) + (line.unit ? " " + line.unit : ""));
        }
        return readings.join("\n");
    }

    component Axis: Item {
        id: axisColumn
        required property bool secondary
        readonly property var axis: secondary ? graph.rightScale : graph.leftScale
        readonly property var policy: secondary ? graph.config.showRight : graph.config.showLabels
        visible: !!axis && !!policy && graph.width >= 220 && graph.model.hasData
        opacity: policy === "hover" && !graph.hover ? 0 : 1
        width: visible ? graph.gutter : 0
        height: parent.height
        Repeater {
            model: axisColumn.axis && axisColumn.visible ? (axisColumn.height >= 90 ? 3 : 2) : 0
            delegate: PanelLabel {
                id: tick
                required property int index
                readonly property var scaleAxis: axisColumn.axis
                readonly property real position: index / (axisColumn.height >= 90 ? 2 : 1)
                width: Math.max(0, axisColumn.width - 3)
                x: axisColumn.secondary ? 3 : 0
                y: position * (axisColumn.height - height)
                color: scaleAxis?.color || Theme.secondary
                horizontalAlignment: axisColumn.secondary ? Text.AlignRight : Text.AlignLeft
                font.pixelSize: Theme.fontSmall
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 9
                maximumLineCount: 1
                elide: Text.ElideRight
                text: {
                    const a = scaleAxis;
                    if (!a) return "";
                    const y = a.hi + position * (a.lo - a.hi);
                    return Bindings.readable(a.log ? Math.pow(10, y) : y, a.options.decimals)
                        + (index === 0 && a.unit ? " " + a.unit : "");
                }
            }
        }
    }
    Axis { id: left; secondary: false; anchors.left: parent.left }
    Axis { id: right; secondary: true; anchors.right: parent.right }

    function retireReadings() {
        plot.discard();
        if (model.hasData) plot.requestPaint();
    }

    DesktopHistoryPlot {
        id: plot
        objectName: "historyPlot"
        anchors.left: left.right
        anchors.right: right.left
        height: parent.height
        gridColor: Theme.separator
        readonly property var snapshot: graph.model
        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("History for %1 · %2").arg(graph.chart.sources.map(s => s.title).join(", ")).arg(graph.chart.period)
        onSnapshotChanged: {
            if (snapshot.hasData) requestPaint();
            else discard();
        }
        function draw(line, barIndex, barCount) {
            const s = line.spec, axis = line.axis;
            const secondary = !!line.stat && graph.config.statTypes[0] !== line.stat;
            const w = width, h = height, view = snapshot;
            const zero = s.log ? h : Math.max(0, Math.min(h, Graph.yAt(s.baseline, axis, h)));
            for (const segment of line.segments) {
                const paint = Graph.colourAt(s, segment[segment.length-1].raw);
                const coordinates = [], colours = [];
                for (const p of segment) {
                    const y = Graph.yAt(p.y, axis, h);
                    if (s.bar) {
                        const bar = Graph.barBox(p, line, graph.config, view, w, barIndex, barCount);
                        coordinates.push(bar.x, y, bar.w);
                    } else {
                        coordinates.push(Graph.xAt(p.x, view, w), y);
                    }
                    if (s.thresholds.length) colours.push(Graph.colourAt(s, p.raw));
                }
                addSegment(s, secondary, zero, paint, coordinates, colours);
            }
        }
        onPaint: {
            if (!snapshot.hasData) return;
            const lines = graph.config.show.graph_order === "reversed" ? snapshot.lines.slice().reverse() : snapshot.lines;
            const bars = lines.filter(s => s.spec.bar).length;
            let bar = 0;
            for (const line of lines) draw(line, line.spec.bar ? bar++ : 0, bars);
        }
        HoverHandler { id: pointer }
        Rectangle {
            visible: pointer.hovered && graph.model.hasData
            width: 1
            x: pointer.point.position.x
            height: parent.height
            color: Theme.secondary
        }
    }
    Rectangle {
        visible: graph.hover && graph.model.hasData && !!hoverLabel.text
        width: Math.min(parent.width, hoverLabel.implicitWidth + 16)
        height: Math.min(parent.height, hoverLabel.implicitHeight + 8)
        x: Math.max(0, Math.min(parent.width - width, pointer.point.position.x < plot.width / 2
            ? plot.x + pointer.point.position.x + 10 : plot.x + pointer.point.position.x - width - 10))
        color: Theme.surface
        border.color: Theme.outline
        radius: Theme.cornerRadius
        PanelLabel {
            id: hoverLabel
            objectName: "historyHoverLabel"
            anchors.fill: parent
            anchors.margins: Theme.spaceXs
            anchors.leftMargin: Theme.spaceS
            text: {
                if (!graph.hover || !graph.model.hasData || plot.width < 1) return "";
                const span = graph.model.end - graph.model.start;
                const stamp = graph.model.start + span * pointer.point.position.x / plot.width;
                return graph.readingsAt(stamp);
            }
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            color: Theme.ink
        }
    }
    PanelLabel {
        visible: !graph.model.hasData && !graph.chart.notice
        anchors.centerIn: parent
        text: graph.chart.loading && graph.config.show.loading_indicator !== false ? qsTr("Loading history…") : qsTr("No recorded history")
    }
}
