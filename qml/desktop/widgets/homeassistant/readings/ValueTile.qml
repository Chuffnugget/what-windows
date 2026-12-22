import QtQuick
import QtQuick.Layouts
import ".."
import "../controls/EntityPresentation.js" as Presentation
import "../../../controls"

RowLayout {
    id: root
    property var tile: null
    readonly property string kind: tile?.definition?.kind || ""
    readonly property var row: tile?.displayRow || ({})
    readonly property bool rawAttribute: !!tile?.sourceBinding?.attribute
    readonly property bool present: !!tile?.hasReading
    readonly property bool away: ["not_home","away"].includes(String(tile?.value))
    readonly property bool active: present && !["off","idle","not_home","false","0"].includes(String(tile.value))
    readonly property bool eventMode: kind === "HaEvent" && !rawAttribute
    readonly property bool presenceMode: kind === "HaPresence" && !rawAttribute
    readonly property date stamp: new Date(eventMode && present ? String(tile.value) : NaN)
    // A small change history using only values already delivered to this tile.
    // Never join two homes or units, or keep a private trace after losing access.
    property var samples: []
    property string seriesKey: ""
    readonly property var sample: kind === "HaValue" && tile?.activeOnBoard && present && Presentation.validNumber(tile.value)
        ? {key: JSON.stringify([tile.sourceBinding.installationId, tile.sourceBinding.registryId,
            tile.sourceBinding.entityId, tile.sourceBinding.attribute, row.registry_id, row.unit]), value: Number(tile.value)} : null
    onSampleChanged: {
        if (!sample) {
            samples = [];
            seriesKey = "";
        } else if (sample.key !== seriesKey) {
            seriesKey = sample.key;
            samples = [sample.value];
        } else if (sample.value !== samples[samples.length - 1]) {
            samples = samples.slice(-31).concat(sample.value);
        }
    }
    spacing: Theme.spaceM
    Rectangle {
        visible: !root.tile?.inCard && (root.presenceMode || root.kind === "HaIndicator" || root.eventMode)
        implicitWidth: 42
        implicitHeight: 42
        radius: root.kind === "HaIndicator" ? width / 2 : 11
        readonly property color tone: root.present && !root.away && root.active ? Theme.accent : Theme.muted
        color: Theme.wash(tone)
        Rectangle {
            visible: root.kind === "HaIndicator"
            anchors.centerIn: parent
            width: 14
            height: width
            radius: width / 2
            color: root.active ? parent.tone : "transparent"
            border.color: parent.tone
            border.width: 2
        }
        Glyph {
            anchors.centerIn: parent
            width: 23
            height: width
            visible: root.presenceMode || root.eventMode
            name: root.eventMode ? "mdi:calendar-clock" : root.away ? "mdi:home-export-outline" : "mdi:account-circle-outline"
            ink: parent.tone
            iconLibrary: root.tile?.iconLibrary ?? null
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        spacing: 2
        ReadingLabel {
            id: mainValue
            Layout.fillWidth: true
            font.pixelSize: root.eventMode ? Theme.fontReading : Theme.readingSize(root.height)
            color: root.present && root.active && !root.away && (root.presenceMode || root.kind === "HaIndicator")
                ? Theme.stateActive : Theme.ink
            text: {
                if (!root.present) return "—";
                if (root.presenceMode && root.away) return qsTr("Away");
                if (root.presenceMode && root.tile.value === "home") return qsTr("Home");
                if (root.eventMode && root.row.attributes?.event_type) return Presentation.humanState(root.row.attributes.event_type);
                if (root.eventMode && !isNaN(root.stamp.getTime())) return Qt.formatTime(root.stamp, Qt.locale().timeFormat(Locale.ShortFormat));
                if (root.kind === "HaIndicator" && !root.rawAttribute) return Presentation.stateLabel(root.row, root.tile.valueText);
                return root.tile.valueText;
            }
        }
        PanelLabel {
            Layout.fillWidth: true
            visible: root.eventMode && root.height >= 56 && !isNaN(root.stamp.getTime())
            text: visible ? Qt.formatDateTime(root.stamp, Qt.locale().dateTimeFormat(Locale.ShortFormat)) : ""
        }
    }
    Loader {
        Layout.preferredWidth: Math.min(152, root.width * 0.38)
        Layout.preferredHeight: Math.min(64, root.height * 0.6)
        active: root.visible && root.samples.length >= 3 && root.width >= 205 && root.height >= 40
            && mainValue.implicitWidth + Theme.spaceM < root.width * 0.62
        visible: active
        sourceComponent: Canvas {
            objectName: "desktopRecentChanges"
            readonly property var values: root.samples
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("Recent changes · %1 samples").arg(values.length)
            onValuesChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                if (values.length < 3 || width < 8 || height < 8) return;
                const lo = Math.min(...values);
                const span = Math.max(...values) - lo || 1;
                ctx.lineWidth = 2;
                ctx.strokeStyle = Theme.accent;
                ctx.lineJoin = "round";
                ctx.beginPath();
                for (let i = 0; i < values.length; ++i) {
                    const x = 3 + i * (width - 6) / (values.length - 1);
                    const y = height - 3 - (values[i] - lo) * (height - 6) / span;
                    if (i) ctx.lineTo(x, y);
                    else ctx.moveTo(x, y);
                }
                ctx.stroke();
                ctx.lineTo(width - 3, height);
                ctx.lineTo(3, height);
                ctx.closePath();
                ctx.fillStyle = Theme.wash(Theme.accent);
                ctx.fill();
            }
        }
    }
}
