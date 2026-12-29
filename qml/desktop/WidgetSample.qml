pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import "controls"

// Static illustrations. Browsing the library must never start a subscription,
// load a camera, change a light or run the performance meter.
Rectangle {
    id: sample
    required property var entry
    readonly property string kind: entry.kind
    readonly property color tint: {
        if (["HaLight", "HaClimate", "HaWeather", "Monitor"].includes(kind)) return Theme.lamp;
        if (["HaGraph", "HaGauge", "HaIndicator", "HaValue", "HaPresence"].includes(kind)) return Theme.stateActive;
        if (entry.pickerCategory === "Dates & timers") return Theme.timeInk;
        if (entry.pickerCategory === "Navigation" || kind === "HaMedia" || kind === "Profiles") return Theme.mediaInk;
        return Theme.accent;
    }
    color: Qt.tint(Theme.inset, Qt.alpha(tint, 0.055))
    radius: Theme.cornerRadius
    Accessible.ignored: true
    Loader {
        anchors.centerIn: parent
        width: Math.min(232, Math.max(0, parent.width - 18))
        height: Math.min(88, parent.height)
        sourceComponent: {
            switch (sample.kind) {
            case "Performance": case "HaGraph": return chart
            case "HaLovelace": case "Profiles": return dashboard
            case "Document": return document
            case "HaGauge": case "HaClimate": return gauge
            case "HaSlider": case "HaLight": case "Monitor": case "HaCover": case "HaFan": return slider
            case "HaToggle": case "HaIndicator": return toggle
            case "HaMedia": return player
            default: return badge
            }
        }
    }

    component Caption: Text {
        color: Theme.ink
        font.family: Theme.fontFamily
        font.weight: Font.DemiBold
        font.pixelSize: Theme.fontCard
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component SampleIcon: Rectangle {
        width: 44
        height: width
        radius: width / 2
        color: Theme.wash(sample.tint)
        Glyph {
            anchors.centerIn: parent
            width: parent.width * 0.54
            height: width
            name: sample.entry.icon
            ink: sample.tint
        }
    }
    Component {
        id: chart
        Item {
            Caption {
                x: 4
                y: 3
                text: sample.kind === "Performance" ? qsTr("Frame time") : qsTr("CPU")
                color: Theme.secondary
            }
            Caption {
                anchors.right: parent.right
                y: 3
                text: sample.kind === "Performance" ? "4.2 ms" : "56 °C"
                color: sample.tint
            }
            Shape {
                id: sparkline
                x: 4
                y: 30
                width: parent.width - 8
                height: 48
                preferredRendererType: Shape.CurveRenderer
                transform: Scale { xScale: Math.max(0, sparkline.width) / 224 }
                ShapePath {
                    strokeColor: sample.tint
                    strokeWidth: 2.2
                    fillColor: "transparent"
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: "M0,32 L9,20 17,26 27,24 33,30 44,10 52,17 61,13 68,16 78,8 84,22 90,20 98,34 106,18 116,26 129,8 136,16 146,13 154,19 164,4 172,10 180,7 188,25 195,20 204,28 216,12 224,17" }
                }
                ShapePath {
                    strokeColor: Qt.alpha(sample.tint, 0.44)
                    strokeWidth: 1.5
                    fillColor: "transparent"
                    PathSvg { path: "M0,39 L15,34 29,37 44,28 59,34 73,27 87,40 105,34 119,37 140,23 154,28 174,20 190,32 203,36 224,25" }
                }
            }
        }
    }
    Component {
        id: dashboard
        Item {
            Repeater {
                model: 3
                delegate: Rectangle {
                    required property int index
                    x: parent.width / 2 - 75 + (index ? 70 : 0)
                    y: 8 + (index === 2 ? 38 : 0)
                    width: index ? 80 : 64
                    height: index ? 32 : 70
                    radius: 7
                    color: index ? Theme.button : Theme.wash(sample.tint)
                    Glyph {
                        anchors.centerIn: parent
                        name: ["mdi:lightbulb-outline", "mdi:thermostat", "mdi:blinds"][parent.index]
                        ink: [Theme.lamp, Theme.secondary, sample.tint][parent.index]
                    }
                }
            }
        }
    }
    Component {
        id: document
        Item {
            Rectangle {
                anchors.centerIn: parent
                width: 120
                height: 74
                radius: 5
                color: Theme.field
                border.color: Theme.outline
                Repeater {
                    model: 5
                    delegate: Rectangle {
                        required property int index
                        x: 12
                        y: 12 + index * 11
                        width: [38, 96, 78, 90, 58][index]
                        height: index ? 3 : 5
                        radius: 1
                        color: index ? Theme.outlineStrong : sample.tint
                    }
                }
                Glyph {
                    anchors.right: parent.right
                    anchors.rightMargin: -8
                    anchors.bottom: parent.bottom
                    name: sample.entry.icon
                    width: 32
                    height: width
                    ink: sample.tint
                }
            }
        }
    }
    Component {
        id: gauge
        Item {
            Shape {
                anchors.centerIn: parent
                width: 120
                height: 64
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: Theme.outline
                    strokeWidth: 8
                    capStyle: ShapePath.RoundCap
                    fillColor: "transparent"
                    PathSvg { path: "M5,60 A55,55 0 0 1 115,60" }
                }
                ShapePath {
                    strokeColor: sample.tint
                    strokeWidth: 8
                    capStyle: ShapePath.RoundCap
                    fillColor: "transparent"
                    PathSvg { path: "M5,60 A55,55 0 0 1 95,17.57" }
                }
            }
            Caption {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: 14
                font.pixelSize: Theme.fontHeading
                text: sample.kind === "HaClimate" ? "21 °C" : "72%"
            }
        }
    }
    Component {
        id: slider
        Item {
            Row {
                anchors.centerIn: parent
                spacing: 16
                SampleIcon {}
                Column {
                    spacing: 8
                    Caption {
                        text: sample.kind === "HaFan" ? qsTr("Medium") : "68%"
                        font.pixelSize: Theme.fontHeading
                    }
                    Rectangle {
                        width: Math.min(128, Math.max(24, sample.width - 120))
                        height: 6
                        color: Theme.outline
                        radius: 3
                        Rectangle {
                            height: 6
                            width: parent.width * 0.68
                            radius: 3
                            color: sample.tint
                            Rectangle { anchors.centerIn: parent; anchors.horizontalCenterOffset: parent.width * 0.5; width: 13; height: 13; radius: 7; color: sample.tint }
                        }
                    }
                }
            }
        }
    }
    Component {
        id: toggle
        Item {
            Row {
                anchors.centerIn: parent
                spacing: 32
                Caption {
                    anchors.verticalCenter: parent.verticalCenter
                    text: sample.kind === "HaToggle" ? qsTr("Desk lamp") : qsTr("Online")
                }
                Rectangle {
                    width: sample.kind === "HaToggle" ? 46 : 18
                    height: sample.kind === "HaToggle" ? 26 : 18
                    radius: 14
                    color: sample.tint
                    Rectangle {
                        visible: sample.kind === "HaToggle"
                        x: 23
                        y: 3
                        width: 20
                        height: 20
                        radius: 10
                        color: Theme.inset
                    }
                }
            }
        }
    }
    Component {
        id: player
        Item {
            Row {
                anchors.centerIn: parent
                spacing: 16
                Repeater {
                    model: ["mdi:skip-previous", "mdi:play-circle", "mdi:skip-next"]
                    delegate: Glyph {
                        required property string modelData
                        required property int index
                        anchors.verticalCenter: parent.verticalCenter
                        name: modelData
                        width: index === 1 ? 46 : 24
                        height: width
                        ink: index === 1 ? sample.tint : Theme.secondary
                    }
                }
            }
        }
    }
    Component {
        id: badge
        Item {
            Row {
                anchors.centerIn: parent
                spacing: Theme.spaceM
                SampleIcon {}
                Caption {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Math.max(30, sample.width - 90))
                    text: ({
                        HomeMarker: qsTr("Home"), JumpLink: qsTr("Kitchen"), HaPage: qsTr("Dashboard"),
                        HaButton: qsTr("Movie time"), HaValue: "21.5 °C", HaNumber: "−   18   +",
                        HaSelect: qsTr("Auto  ▾"), HaText: qsTr("Aa  |"), HaDate: "24 Apr", HaTime: "08:30",
                        HaDateTime: "24 Apr  ·  08:30", HaVacuum: qsTr("Docked"), HaLock: qsTr("Locked"),
                        HaAlarm: qsTr("Armed"), HaTimer: "00:04:30", HaCamera: qsTr("Front door"),
                        HaWeather: "18 °C", HaCalendar: qsTr("10:00  Meeting"), HaEvent: qsTr("Just now"),
                        HaPresence: qsTr("Home"), HaAdvanced: "light.turn_on", HaAdministration: qsTr("Settings"),
                        HaEntity: qsTr("Choose entity")
                    })[sample.kind] || sample.entry.title
                    font.pixelSize: Theme.fontSection
                }
            }
        }
    }
}
