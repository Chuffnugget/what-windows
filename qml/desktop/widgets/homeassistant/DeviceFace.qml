import QtQuick
import QtQuick.Layouts
import "../../controls"
import "controls/EntityPresentation.js" as Presentation

RowLayout {
    id: face
    property var tile: null
    property bool compact: false
    property bool spacious: false
    property string stateObjectName: ""
    property bool showThermostatTarget: true
    property bool showDeviceLevel: true
    readonly property var row: tile?.displayRow || ({})
    readonly property var attrs: row.attributes || ({})
    readonly property string domain: tile?.sourceBinding?.attribute ? "" : row.domain || ""
    readonly property string deviceState: String(row.state ?? "")
    readonly property bool available: !!tile?.hasReading
    readonly property string reported: tile?.sourceBinding?.attribute ? tile.valueText : Presentation.stateLabel(row, tile?.valueText || "")
    readonly property bool thermostat: ["climate", "water_heater"].includes(domain)
    readonly property double timerFinish: domain === "timer" && deviceState === "active" && attrs.finishes_at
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
        if (domain === "media_player" && attrs.media_title && !["idle","off","standby"].includes(deviceState)) return attrs.media_title;
        if (Number.isFinite(timerFinish)) {
            const seconds = Math.max(0, Math.ceil((timerFinish - now) / 1000));
            return Math.floor(seconds / 3600) + ":" + String(Math.floor(seconds / 60) % 60).padStart(2, "0")
                + ":" + String(seconds % 60).padStart(2, "0");
        }
        if (domain === "timer" && attrs.remaining && ["active","paused"].includes(deviceState)) return attrs.remaining;
        if (showDeviceLevel && domain === "fan" && deviceState !== "off" && Presentation.validNumber(attrs.percentage)) return qsTr("%1%").arg(attrs.percentage);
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
        if (domain === "timer" && deviceState === "active" && attrs.finishes_at) {
            const end = new Date(attrs.finishes_at);
            if (!isNaN(end.getTime())) return qsTr("Ends at %1").arg(Qt.formatTime(end, Qt.locale().timeFormat(Locale.ShortFormat)));
        }
        if (domain === "timer") return headline !== reported ? reported : "";
        if (domain === "cover") return ["opening","closing"].includes(deviceState) ? reported : "";
        if (domain === "vacuum" && attrs.status && attrs.status !== deviceState) return Presentation.humanState(attrs.status);
        return "";
    }
    readonly property real level: {
        const value = domain === "cover" ? attrs.current_position : domain === "fan" ? attrs.percentage
            : domain === "media_player" && Presentation.validNumber(attrs.volume_level) ? 100 * attrs.volume_level : undefined;
        return available && Presentation.validNumber(value) ? Math.min(1, Math.max(0, value / 100)) : -1;
    }
    readonly property color tint: {
        if (domain === "alarm_control_panel" && ["triggered","pending"].includes(deviceState)) return Theme.error;
        if (domain === "lock" && ["unlocked","jammed"].includes(deviceState)) return Theme.warning;
        if (thermostat && (attrs.hvac_action === "heating" || deviceState === "heat")) return Theme.warning;
        if (domain === "media_player") return Theme.mediaInk;
        if (domain === "timer") return Theme.timeInk;
        return Theme.widgetIconColor(tile?.widgetSettings);
    }
    readonly property string glyph: {
        switch (domain) {
        case "climate": case "water_heater": return "mdi:thermometer";
        case "media_player": return attrs.device_class === "tv" ? "mdi:television" : "mdi:music-note";
        case "cover": return Number(attrs.current_position) > 0 ? "mdi:blinds-open" : "mdi:blinds";
        case "fan": return deviceState === "off" ? "mdi:fan-off" : "mdi:fan";
        case "vacuum": return "mdi:robot-vacuum";
        case "lock": return deviceState === "unlocked" ? "mdi:lock-open-variant" : "mdi:lock";
        case "alarm_control_panel": return deviceState === "triggered" ? "mdi:shield-alert" : "mdi:shield-home";
        case "timer": return "mdi:timer-outline";
        default: return "";
        }
    }
    visible: available && tile?.widgetSettings?.presentation?.secondary_info !== "none"
    spacing: Theme.spaceM
    Loader {
        // Artwork is an independently authorised HA image, never an external URL.
        // One cancellable read per revision. Destruction drops the bytes on revoke.
        id: cover
        active: face.domain === "media_player" && face.available && !!face.tile?.activeOnBoard
                && face.tile?.widgetSettings?.presentation?.secondary_info !== "none"
                && face.tile?.widgetSettings?.presentation?.hide?.artwork !== true
                && face.tile?.widgetSettings?.presentation?.artwork !== "none"
                && !!face.row.artwork?.registry_id && !!face.row.artwork?.revision
                && !!face.tile?.sourceBinding?.installationId && !!face.tile?.bridge
        visible: active && status === Loader.Ready && item?.ready === true
        Layout.preferredWidth: face.compact ? 36 : face.spacious ? 62 : 46
        Layout.preferredHeight: Layout.preferredWidth
        sourceComponent: Image {
            id: art
            objectName: "desktopMediaArtwork"
            readonly property bool ready: status === Image.Ready
            readonly property var bridge: face.tile?.bridge
            readonly property string installation: face.tile?.sourceBinding?.installationId || ""
            readonly property string identity: JSON.stringify([installation, face.row.entity_id, face.row.artwork])
            property string requestId: ""
            property string requested: ""
            asynchronous: true
            cache: false
            retainWhileLoading: false
            fillMode: Image.PreserveAspectCrop
            sourceSize: Qt.size(144, 144)
            Accessible.name: qsTr("Album cover")
            function discard() {
                if (requestId && bridge) bridge.cancel(requestId);
                requestId = "";
                source = "";
            }
            signal fetchRequested()
            onFetchRequested: fetch()
            function fetch() {
                if (!cover.active || !bridge || !installation || !face.row.artwork || requested === identity) return;
                const picture = face.row.artwork;
                requested = identity;
                requestId = bridge.detail(installation, {entity_id: picture.entity_id, registry_id: picture.registry_id}, "image", {});
            }
            onIdentityChanged: {
                discard();
                requested = "";
                Qt.callLater(fetchRequested);
            }
            Component.onCompleted: Qt.callLater(fetchRequested)
            Component.onDestruction: discard()
            Connections {
                target: art.requestId ? art.bridge ?? null : null
                function onResult(id, ok, payload) {
                    if (!art.requestId || id !== art.requestId || art.requested !== art.identity) return;
                    art.requestId = "";
                    const image = payload.data?.image;
                    if (ok && typeof image === "string" && /^data:image\/(jpeg|png|webp);base64,/.test(image))
                        art.source = image;
                }
            }
        }
    }
    Rectangle {
        visible: !!face.glyph && !face.tile?.inCard && !cover.visible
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
            font.features: ({"tnum": 1})
            color: face.tile?.inCard && (face.thermostat || ["lock", "alarm_control_panel", "timer"].includes(face.domain)) ? face.tint : Theme.ink
            font.pixelSize: face.domain === "media_player" ? (face.spacious ? Theme.fontHeading : Theme.fontSection)
                : face.compact ? Theme.fontHeading : face.spacious ? Theme.fontMetric : Theme.fontReading
            font.weight: Font.DemiBold
            maximumLineCount: 1
            elide: Text.ElideRight
        }
        PanelLabel {
            Layout.fillWidth: true
            visible: !!text && !(face.compact && face.domain === "fan" && !face.showDeviceLevel)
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
