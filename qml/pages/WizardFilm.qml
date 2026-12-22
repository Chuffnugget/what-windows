pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import "../controls"

// Vector walkthroughs run on the scene graph at the display's refresh rate.
// They need no video decoder, network connection or access to real home data.
Item {
    id: film
    objectName: "wizardFilm"
    required property bool desktop
    required property bool mqtt
    required property int route
    property bool inViewport: true
    property bool playing: Theme.animationsEnabled
    property real time: 0
    readonly property real t: Theme.animationsEnabled || playing || time > 0 ? time : 0.79
    readonly property bool presented: inViewport && visible && !!Window.window?.visible && Window.window.visibility !== Window.Minimized
    readonly property color cyan: "#40d6ff"
    readonly property color mint: "#89edbd"
    readonly property color pale: "#d9ecfc"
    readonly property color muted: "#90a9bf"

    function ramp(a, b) {
        const v = Math.max(0, Math.min(1, (t - a) / (b - a)));
        return v * v * (3 - 2 * v);
    }

    FrameAnimation {
        running: film.presented && film.playing
        onTriggered: film.time = (film.time + Math.min(0.05, frameTime) / 8) % 1
    }
    Connections {
        target: Theme
        function onAnimationsEnabledChanged() { film.playing = Theme.animationsEnabled; }
    }

    component Caption: Text {
        font.family: "Segoe UI"
        font.pixelSize: 17
        font.weight: Font.DemiBold
        color: film.pale
        textFormat: Text.PlainText
    }
    component Tile: Rectangle {
        radius: 15
        border.color: "#345773"
        color: "#182c41"
    }

    Rectangle {
        id: viewport
        width: parent.width
        height: width * 0.59
        radius: 12
        color: "#0e1c2a"
        clip: true
        Item {
            id: stage
            width: 560
            height: 330
            scale: viewport.width / width
            transformOrigin: Item.TopLeft
            Repeater {
                model: 19
                Rectangle {
                    required property int index
                    x: 10 + index * 30
                    height: 330
                    width: 1
                    color: "#1a3448"
                }
            }
            Repeater {
                model: 11
                Rectangle {
                    required property int index
                    y: 15 + index * 30
                    width: 560
                    height: 1
                    color: "#1a3448"
                }
            }
            Loader {
                anchors.fill: parent
                sourceComponent: film.desktop ? board : routes
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.color: "#345773"
        }
    }

    Component {
        id: board
        Item {
            id: demo
            readonly property real drag: film.ramp(0.14,0.42)
            readonly property real drop: film.ramp(0.4,0.46)
            readonly property real switchOn: film.ramp(0.68,0.73) - film.ramp(0.92,0.98)
            readonly property real reset: film.ramp(0.9,1)
            readonly property real approach: film.ramp(0.46,0.66)
            readonly property real cursorX: (462 - 50 * drag - 137 * approach) * (1-reset) + 462 * reset
            readonly property real cursorY: (56 + 151 * drag - 115 * approach) * (1-reset) + 56 * reset
            Caption { x: 38; y: 28; text: "WHAT Desktop"; font.pixelSize: 21 }
            Caption { x: 354; y: 32; color: film.muted; text: "Home     + Add" }

            Tile {
                x: 40; y: 75; width: 270; height: 90
                color: Qt.tint("#182c41", Qt.rgba(1,0.75,0.33,0.22*demo.switchOn))
                Rectangle {
                    x: 15; y: 18; width: 54; height: 54; radius: 27
                    color: demo.switchOn > 0.5 ? "#6b5835" : "#283e52"
                    Rectangle {
                        x: 16; y: 11; width: 22; height: 23; radius: 12
                        color: demo.switchOn > 0.5 ? "#ffda79" : film.muted
                    }
                    Rectangle { x: 22; y: 32; width: 10; height: 9; radius: 3; color: "#dfecf2" }
                }
                Caption { x: 82; y: 19; text: "Desk lamp" }
                Caption { x: 82; y: 47; color: film.muted; text: demo.switchOn > 0.5 ? "On" : "Off" }
                Rectangle {
                    x: 206; y: 31; width: 49; height: 28; radius: 14
                    color: demo.switchOn > 0.5 ? film.mint : "#456079"
                    Rectangle {
                        x: 4 + 21 * demo.switchOn; y: 4; width: 20; height: 20; radius: 10
                        color: "#f7fbff"
                    }
                }
            }
            Tile {
                x: 40; y: 180; width: 270; height: 120
                Caption { x: 18; y: 12; text: "Office" }
                Caption { x: 169; y: 12; text: "21.8 °C"; color: film.cyan }
                Shape {
                    x: 16; y: 40
                    ShapePath {
                        fillColor: "transparent"
                        strokeColor: film.cyan
                        strokeWidth: 4
                        capStyle: ShapePath.RoundCap
                        startX: 0; startY: 53
                        PathCubic { control1X: 31; control1Y: 53; control2X: 32; control2Y: 20; x: 65; y: 34 }
                        PathCubic { control1X: 118; control1Y: 59; control2X: 131; control2Y: 2; x: 163; y: 25 }
                        PathCubic { control1X: 197; control1Y: 47; control2X: 211; control2Y: 12; x: 236; y: 17 }
                    }
                }
            }
            Rectangle {
                x: 326; y: 75; width: 194; height: 225; radius: 15
                color: Qt.rgba(0.07,0.47,0.65,0.13)
                border.color: film.cyan
                opacity: 0.18 + 0.82 * (film.ramp(0.12,0.32) - film.ramp(0.42,0.49))
                Caption { anchors.centerIn: parent; text: "+"; font.pixelSize: 36; color: film.cyan }
            }
            Tile {
                x: demo.cursorX * (1-demo.drop) + 326 * demo.drop - 97 * (1-demo.drop)
                y: demo.cursorY * (1-demo.drop) + 75 * demo.drop - 112 * (1-demo.drop)
                width: 194; height: 225
                scale: 0.36 + 0.64 * film.ramp(0.14,0.43)
                opacity: film.ramp(0.08,0.13) * (1-demo.reset)
                color: "#243e55"
                Caption { x: 17; y: 10; text: "Notes.docx"; font.pixelSize: 16 }
                Rectangle {
                    x: 17; y: 42; width: 160; height: 165; radius: 5; color: "#e6f2fa"
                    Rectangle { x: 14; y: 15; width: 91; height: 9; radius: 4; color: "#38799c" }
                    Repeater {
                        model: 7
                        Rectangle {
                            required property int index
                            x: 14; y: 44 + 14 * index
                            width: [126,107,90,125,67,114,94][index]
                            height: 5; radius: 2; color: "#a1bbca"
                        }
                    }
                }
            }
            Shape {
                x: demo.cursorX; y: demo.cursorY
                scale: 1 - 0.32 * (film.ramp(0.65,0.68) - film.ramp(0.68,0.73))
                ShapePath {
                    strokeColor: "#102030"; strokeWidth: 2; fillColor: "#ffffff"
                    startX: 0; startY: 0
                    PathLine { x: 5; y: 30 }
                    PathLine { x: 12; y: 22 }
                    PathLine { x: 19; y: 34 }
                    PathLine { x: 25; y: 30 }
                    PathLine { x: 18; y: 19 }
                    PathLine { x: 29; y: 17 }
                    PathLine { x: 0; y: 0 }
                }
            }
        }
    }

    Component {
        id: routes
        Item {
            id: connection
            readonly property bool both: film.route === 2
            Caption { x: 38; y: 28; text: film.mqtt ? "MQTT broker" : "WHAT API"; font.pixelSize: 21 }
            Repeater {
                model: connection.both ? 2 : 1
                Item {
                    id: track
                    required property int index
                    readonly property bool remote: index === 1 || film.route === 1
                    readonly property real shift: (film.t * 3 + index * 0.5) % 1
                    x: 156
                    y: connection.both ? 125 + 76 * index : 165
                    width: 248; height: 2
                    Rectangle { anchors.fill: parent; color: "#43657d" }
                    Caption {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: -33
                        text: track.remote ? "Cloud" : "LAN"
                        color: track.remote ? film.mint : film.cyan
                    }
                    Repeater {
                        model: 5
                        Rectangle {
                            required property int index
                            width: 12 - index * 1.5; height: width; radius: width/2
                            color: track.remote ? film.mint : film.cyan
                            opacity: 1 - index * 0.18
                            x: (track.remote ? track.shift : 1-track.shift) * track.width
                                + (track.remote ? -1 : 1) * (index * 14) - radius
                            y: 1-radius
                            visible: x >= 0 && x <= track.width
                        }
                    }
                }
            }
            Tile {
                x: 32; y: 91; width: 126; height: 147
                Rectangle {
                    x: 22; y: 24; width: 82; height: 57; radius: 6; color: "#234761"
                    border.width: 3; border.color: film.cyan
                    Caption { anchors.centerIn: parent; text: "W"; font.pixelSize: 28; color: film.cyan }
                }
                Rectangle { x: 59; y: 80; width: 8; height: 12; color: film.cyan }
                Rectangle { x: 43; y: 90; width: 40; height: 4; radius: 2; color: film.cyan }
                Caption { anchors.horizontalCenter: parent.horizontalCenter; y: 107; text: "This PC" }
            }
            Tile {
                x: 402; y: 91; width: 126; height: 147
                Shape {
                    x: 23; y: 21
                    ShapePath {
                        strokeColor: film.mint; strokeWidth: 4; fillColor: "#204941"
                        startX: 4; startY: 35
                        PathLine { x: 40; y: 4 }
                        PathLine { x: 76; y: 35 }
                        PathLine { x: 76; y: 69 }
                        PathLine { x: 49; y: 69 }
                        PathLine { x: 49; y: 45 }
                        PathLine { x: 31; y: 45 }
                        PathLine { x: 31; y: 69 }
                        PathLine { x: 4; y: 69 }
                        PathLine { x: 4; y: 35 }
                    }
                }
                Caption { anchors.horizontalCenter: parent.horizontalCenter; y: 107; text: "Home" }
            }
            Caption {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 270; color: film.muted
                text: film.mqtt ? "One shared broker" : connection.both ? "Local first, cloud fallback"
                    : film.route === 1 ? "Outbound connection" : "Direct connection"
            }
        }
    }

    Rectangle {
        y: viewport.height
        width: parent.width * film.t
        height: 2
        color: Theme.accent
    }
    QuietButton {
        id: play
        objectName: "wizardPlayback"
        anchors.top: viewport.bottom
        text: film.playing ? "Ⅱ   Pause preview" : "▷   Play preview"
        onClicked: film.playing = !film.playing
    }
    Text {
        anchors.right: parent.right
        anchors.verticalCenter: play.verticalCenter
        text: "0:0" + Math.min(8, Math.floor(film.t * 8)) + "  /  0:08"
        color: Theme.muted
        font.pixelSize: Theme.fontCaption
    }
}
