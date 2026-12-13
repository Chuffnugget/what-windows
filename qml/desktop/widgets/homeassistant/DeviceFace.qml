import QtQuick
import QtQuick.Layouts
import "../../controls"
import "controls/EntityPresentation.js" as Presentation

RowLayout {
    id: face
    property var tile: null
    property string stateObjectName: ""
    property bool showThermostatTarget: true
    property bool showDeviceLevel: true
    readonly property var row: tile?.displayRow || ({})
    readonly property var attrs: row.attributes || ({})
    readonly property string domain: tile?.sourceBinding?.attribute ? "" : row.domain || ""
    readonly property string state: String(row.state ?? "")
    readonly property bool available: !!tile?.hasReading
    readonly property string reported: tile?.sourceBinding?.attribute ? tile.valueText : Presentation.stateLabel(row, tile?.valueText || "")
    readonly property bool thermostat: ["climate", "water_heater"].includes(domain)
    readonly property double timerFinish: domain === "timer" && state === "active" && attrs.finishes_at
        ? Date.parse(attrs.finishes_at) : NaN
    property double now: Date.now()
    Timer {
        interval: 1000
        repeat: true
        triggeredOnStart: true
        running: face.visible && !!face.tile?.activeOnBoard && Number.isFinite(face.timerFinish) && face.now < face.timerFinish
        onTriggered: face.now = Date.now()
    }
    readonly property string headline: {
        if (!available) return "";
        if (thermostat && Presentation.validNumber(attrs.current_temperature))
            return Presentation.displayNumber(row, "temperature", attrs.current_temperature);
        if (domain === "media_player" && attrs.media_title && !["idle","off","standby"].includes(state)) return attrs.media_title;
        if (Number.isFinite(timerFinish)) {
            const seconds = Math.max(0, Math.ceil((timerFinish - now) / 1000));
            return Math.floor(seconds / 3600) + ":" + String(Math.floor(seconds / 60) % 60).padStart(2, "0")
                + ":" + String(seconds % 60).padStart(2, "0");
        }
        if (domain === "timer" && attrs.remaining && ["active","paused"].includes(state)) return attrs.remaining;
        if (showDeviceLevel && domain === "fan" && state !== "off" && Presentation.validNumber(attrs.percentage)) return qsTr("%1%").arg(attrs.percentage);
        if (showDeviceLevel && domain === "cover" && Presentation.validNumber(attrs.current_position)) return qsTr("%1% open").arg(attrs.current_position);
        return reported;
    }
    readonly property string caption: {
        if (!available) return "";
        if (thermostat) {
            const target = Presentation.validNumber(attrs.temperature) ? qsTr("Target %1").arg(Presentation.displayNumber(row, "temperature", attrs.temperature))
                : Presentation.validNumber(attrs.target_temp_low) && Presentation.validNumber(attrs.target_temp_high)
                ? qsTr("Target %1 – %2").arg(Presentation.displayNumber(row, "temperature", attrs.target_temp_low)).arg(Presentation.displayNumber(row, "temperature", attrs.target_temp_high)) : "";
            return [attrs.hvac_action ? Presentation.humanState(attrs.hvac_action) : headline !== reported ? reported : "", showThermostatTarget ? target : ""].filter(Boolean).join("  ·  ");
        }
        if (domain === "media_player") return [headline !== reported ? reported : "", headline !== reported ? attrs.media_artist : attrs.source].filter(Boolean).join("  ·  ");
        if (domain === "fan") return [headline !== reported ? reported : "", Presentation.humanState(attrs.preset_mode)].filter(Boolean).join("  ·  ");
        if (domain === "timer" && state === "active" && attrs.finishes_at) {
            const end = new Date(attrs.finishes_at);
            if (!isNaN(end.getTime())) return qsTr("Ends at %1").arg(Qt.formatTime(end, Qt.locale().timeFormat(Locale.ShortFormat)));
        }
        if (domain === "timer") return headline !== reported ? reported : "";
        if (domain === "cover") return ["opening","closing"].includes(state) ? reported : "";
        if (domain === "vacuum" && attrs.status && attrs.status !== state) return Presentation.humanState(attrs.status);
        return "";
    }
    readonly property real level: {
        const value = domain === "cover" ? attrs.current_position : domain === "fan" ? attrs.percentage
            : domain === "media_player" && Presentation.validNumber(attrs.volume_level) ? 100 * attrs.volume_level : undefined;
        return available && Presentation.validNumber(value) ? Math.min(1, Math.max(0, value / 100)) : -1;
    }
    readonly property color tint: {
        if (domain === "alarm_control_panel" && ["triggered","pending"].includes(state)) return Theme.error;
        if (domain === "lock" && ["unlocked","jammed"].includes(state)) return Theme.warning;
        if (thermostat && (attrs.hvac_action === "heating" || state === "heat")) return Theme.warning;
        if (domain === "media_player") return Theme.mediaInk;
        if (domain === "timer") return Theme.timeInk;
        return Theme.widgetIconColor(tile?.widgetSettings);
    }
    readonly property string glyph: {
        switch (domain) {
        case "climate": case "water_heater": return "mdi:thermometer";
        case "media_player": return attrs.device_class === "tv" ? "mdi:television" : "mdi:music-note";
        case "cover": return Number(attrs.current_position) > 0 ? "mdi:blinds-open" : "mdi:blinds";
        case "fan": return state === "off" ? "mdi:fan-off" : "mdi:fan";
        case "vacuum": return "mdi:robot-vacuum";
        case "lock": return state === "unlocked" ? "mdi:lock-open-variant" : "mdi:lock";
        case "alarm_control_panel": return state === "triggered" ? "mdi:shield-alert" : "mdi:shield-home";
        case "timer": return "mdi:timer-outline";
        default: return "";
        }
    }
    visible: available
    spacing: Theme.spaceM
    Rectangle {
        visible: !!face.glyph && !face.tile?.inCard
        implicitWidth: 44
        implicitHeight: 44
        radius: 12
        color: Theme.wash(face.tint)
        Glyph {
            anchors.centerIn: parent
            width: 25
            height: width
            visible: face.domain !== "cover" || face.level < 0
            name: face.glyph
            ink: face.tint
            iconLibrary: face.tile?.iconLibrary ?? null
            Accessible.ignored: true
        }
        Item {
            anchors.centerIn: parent
            width: 24
            height: 26
            visible: face.domain === "cover" && face.level >= 0
            Accessible.ignored: true
            Rectangle { width: parent.width; height: 3; radius: 1; color: face.tint }
            Rectangle { width: 1; height: parent.height; color: face.tint; opacity: 0.55 }
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: face.tint; opacity: 0.55 }
            Repeater {
                model: 5
                Rectangle {
                    required property int index
                    x: 2; width: parent.width - 4; height: 2; radius: 1
                    y: 4 + index * (1 + (1 - face.level) * 3.5)
                    color: face.tint
                }
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        spacing: 2
        PanelLabel {
            objectName: face.stateObjectName
            Layout.fillWidth: true
            text: face.headline
            color: face.tile?.inCard && ["lock", "alarm_control_panel", "timer"].includes(face.domain) ? face.tint : Theme.ink
            font.pixelSize: face.domain === "media_player" ? Theme.fontSection : Theme.fontReading
            font.weight: Font.DemiBold
            maximumLineCount: 1
            elide: Text.ElideRight
        }
        PanelLabel {
            Layout.fillWidth: true
            visible: !!text
            text: face.caption
            maximumLineCount: 1
            elide: Text.ElideRight
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: 3
            visible: face.showDeviceLevel && face.level >= 0 && ["fan","cover"].includes(face.domain)
            implicitHeight: 4
            radius: 2
            color: Theme.outline
            Rectangle {
                height: parent.height
                width: parent.width * Math.max(0, face.level)
                radius: 2
                color: face.tint
            }
        }
    }
}
