pragma ComponentBehavior: Bound
import QtQuick
import "../controls"

Item {
    id: diagram
    objectName: "lovelaceDisplayPreview"
    required property var screens
    readonly property var layout: {
        const count = Math.min(32, screens?.length || 0);
        const groups = new Map();
        let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity;
        let primary = "";
        for (let i = 0; i < count; ++i) {
            const s = screens[i];
            if (!s || ![s.x,s.y,s.width,s.height,s.number].every(n => Number.isInteger(n) && Math.abs(n) <= 65536)
                    || s.width <= 0 || s.height <= 0 || s.number < 1 || s.number > 32) continue;
            left = Math.min(left,s.x);
            top = Math.min(top,s.y);
            right = Math.max(right,s.x+s.width);
            bottom = Math.max(bottom,s.y+s.height);
            const key = [s.x,s.y,s.width,s.height].join(",");
            if (!groups.has(key)) groups.set(key, {x:s.x, y:s.y, w:s.width, h:s.height, labels:[], primary:false});
            const screen = groups.get(key);
            screen.labels.push(s.number);
            if (s.primary === true) {
                screen.primary = true;
                primary = qsTr("Primary %1  ·  %2 × %3").arg(s.number).arg(s.width).arg(s.height);
            }
        }
        return {tiles:Array.from(groups.values()), x:left, y:top, width:right-left, height:bottom-top, primary:primary};
    }
    implicitHeight: layout.tiles.length ? 162 : 0
    clip: true

    Rectangle {
        id: plot
        width: parent.width
        height: Math.max(0, parent.height - caption.height - Theme.spaceXs)
        color: Theme.inset
        radius: Theme.cornerRadius
        readonly property real ratio: diagram.layout.tiles.length
            ? Math.max(0, Math.min((width-16)/diagram.layout.width,(height-16)/diagram.layout.height)) : 0
        Repeater {
            model: diagram.layout.tiles
            Rectangle {
                id: panel
                required property var modelData
                objectName: "displayPanel-" + modelData.labels.join("-")
                x: (plot.width - diagram.layout.width * plot.ratio)/2 + (modelData.x-diagram.layout.x) * plot.ratio + 1
                y: (plot.height - diagram.layout.height * plot.ratio)/2 + (modelData.y-diagram.layout.y) * plot.ratio + 1
                width: Math.max(1, modelData.w * plot.ratio - 2)
                height: Math.max(1, modelData.h * plot.ratio - 2)
                color: modelData.primary ? Theme.selected : Theme.button
                border.color: modelData.primary ? Theme.accent : Theme.cardEdge
                radius: Math.min(6,width/4,height/4)
                clip: true
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Display %1, %2 by %3").arg(modelData.labels.join(" + ")).arg(modelData.w).arg(modelData.h)
                PanelLabel {
                    anchors.centerIn: parent
                    width: Math.max(0, parent.width - 4)
                    text: panel.modelData.labels.join(" + ")
                    color: panel.modelData.primary ? Theme.accent : Theme.ink
                    font.pixelSize: Math.max(10,Math.min(26,panel.height * .42,panel.width * .4))
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
        }
    }
    PanelLabel {
        id: caption
        objectName: "displayDiagramCaption"
        anchors.bottom: parent.bottom
        width: parent.width
        maximumLineCount: 1
        text: diagram.layout.primary || qsTr("Display arrangement")
        horizontalAlignment: Text.AlignHCenter
        color: Theme.secondary
        elide: Text.ElideRight
    }
}
