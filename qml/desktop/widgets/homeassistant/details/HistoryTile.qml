import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"

DetailView {
    id: chart
    property bool showReading: true
    kind: "history"
    readonly property var points: (detailData.points || []).map(point => ({x: Date.parse(point.time), y: Number(point.value)})).filter(p => Number.isFinite(p.x) && Number.isFinite(p.y))
    onPointsChanged: plot.requestPaint()
    RowLayout {
        Layout.fillWidth: true
        visible: chart.showReading
        ReadingLabel { Layout.fillWidth: true; text: chart.tile?.hasReading ? chart.tile.valueText : "—" }
        PanelLabel { text: qsTr("Last hour"); font.pixelSize: Theme.fontSmall }
    }
    Canvas {
        id: plot
        Layout.fillWidth: true
        Layout.fillHeight: true
        implicitHeight: 46
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        readonly property color stroke: Theme.widgetIconColor(chart.tile?.widgetSettings)
        readonly property color gridInk: Theme.separator
        onGridInkChanged: requestPaint()
        onStrokeChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d"), points = chart.points;
            ctx.clearRect(0,0,width,height);
            if (!points.length) return;
            const x0 = points[0].x, x1 = points[points.length-1].x;
            let lo = points[0].y, hi = lo;
            for (const p of points) { lo = Math.min(lo,p.y); hi = Math.max(hi,p.y); }
            ctx.strokeStyle = gridInk; ctx.lineWidth = 1; ctx.beginPath();
            for (const y of [0.25,0.5,0.75]) { ctx.moveTo(0, y * height); ctx.lineTo(width, y * height); }
            ctx.stroke();
            ctx.strokeStyle = stroke; ctx.fillStyle = stroke; ctx.lineWidth = 2; ctx.lineJoin = "round"; ctx.beginPath();
            if (points.length === 1) { ctx.arc(width/2,height/2,2,0,2*Math.PI); ctx.fill(); return; }
            points.forEach((p,i) => {
                const x = (p.x-x0)/Math.max(1,x1-x0)*width;
                const y = lo === hi ? height/2 : 2+(hi-p.y)/(hi-lo)*Math.max(0,height-4);
                if (i) ctx.lineTo(x,y); else ctx.moveTo(x,y);
            });
            ctx.stroke();
            ctx.lineTo(width,height); ctx.lineTo(0,height); ctx.closePath();
            ctx.globalAlpha = 0.1; ctx.fill(); ctx.globalAlpha = 1;
        }
        PanelLabel {
            anchors.centerIn: parent
            visible: chart.ready && !chart.pending && !chart.message && !chart.points.length
            text: qsTr("No recorded history")
        }
    }
}
