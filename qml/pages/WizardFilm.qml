pragma ComponentBehavior: Bound
import QtQuick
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
    property real time: 0
    readonly property real t: Theme.animationsEnabled ? time : 0.79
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
        running: film.presented && Theme.animationsEnabled
        onTriggered: film.time = (film.time + Math.min(0.05, frameTime) / 8) % 1
    }
    onRouteChanged: time = 0
    onMqttChanged: time = 0
    onDesktopChanged: time = 0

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

    // Cache the fixed vector paths as images. The software renderer then clips them
    // with the rest of the film, including on fractional-scale displays.
    component SvgIcon: Image {
        sourceSize: Qt.size(width * 2, height * 2)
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
                SvgIcon {
                    x: 13; y: 40; width: 242; height: 64
                    source: "../../assets/wizard/graph.svg"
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
            SvgIcon {
                x: demo.cursorX - 2; y: demo.cursorY - 2; width: 34; height: 38
                transformOrigin: Item.TopLeft
                scale: 1 - 0.32 * (film.ramp(0.65,0.68) - film.ramp(0.68,0.73))
                source: "../../assets/wizard/pointer.svg"
            }
        }
    }

    component Pathway: Item {
        id: path
        required property real dx
        required property real dy
        required property real progress
        required property color shade
        transformOrigin: Item.TopLeft
        rotation: Math.atan2(dy, dx) * 180 / Math.PI
        width: Math.hypot(dx, dy)
        Rectangle { width: path.width; height: 3; radius: 1.5; color: Qt.alpha(path.shade, 0.25) }
        Rectangle {
            width: Math.min(1, path.progress) * path.width
            height: 3; radius: 1.5; color: path.shade
            Repeater {
                model: 2
                Rectangle {
                    required property int index
                    width: 13; height: 4; radius: 2
                    x: parent.width - width; y: -0.5
                    rotation: index ? 38 : -38
                    transformOrigin: Item.Right
                    color: path.shade
                }
            }
        }
        Rectangle {
            x: (path.progress % 1) * path.width - 5
            y: -3.5; width: 10; height: 10; radius: 5
            color: path.shade
        }
    }

    Component {
        id: routes
        Item {
            id: connection
            readonly property bool both: !film.mqtt && film.route === 2
            readonly property real failed: both ? film.ramp(0.25, 0.31) : 0
            readonly property real remote: both ? film.ramp(0.37, 0.51) : film.route === 1 ? 1 : 0
            readonly property real travel: Math.max(0, (film.t - (both ? 0.48 : 0.05)) * 5)
            readonly property color red: "#ff7d82"
            opacity: 1 - film.ramp(0.94, 1) * 0.65
            Caption {
                anchors.horizontalCenter: parent.horizontalCenter; y: 18
                text: film.mqtt ? (film.route ? qsTr("Cloud MQTT broker") : qsTr("Local MQTT broker"))
                    : connection.both ? qsTr("LAN + cloud") : film.route ? qsTr("Cloud") : qsTr("Local network")
            }
            Item {
                width: parent.width
                visible: !film.mqtt && film.route !== 1
                opacity: 1 - connection.remote * 0.27
                Pathway {
                    x: 401; y: 157; dx: connection.both ? -100 : -242; dy: 0
                    progress: connection.both ? film.ramp(0.04, 0.25) : film.t * 4
                    shade: connection.failed ? connection.red : film.cyan
                }
                Caption {
                    x: 261; y: 136; text: "×"; font.pixelSize: 36
                    color: connection.red
                    scale: connection.failed
                    opacity: connection.failed
                }
                Caption {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 186
                    text: connection.failed ? qsTr("Out of LAN range") : qsTr("WHAT API")
                    color: connection.failed ? connection.red : film.cyan
                }
            }
            Item {
                width: parent.width
                visible: !film.mqtt && connection.remote > 0
                opacity: connection.remote
                y: (1 - connection.remote) * -28
                Pathway { x: 158; y: 104; dx: 65; dy: -19; progress: connection.travel; shade: film.mint }
                Pathway { x: 338; y: 85; dx: 63; dy: 19; progress: Math.max(0, connection.travel - 0.6); shade: film.mint }
                SvgIcon {
                    objectName: "wizardCloud"
                    x: 228; y: 48; width: 104; height: 62
                    source: "../../assets/wizard/cloud.svg"
                }
                Caption { anchors.horizontalCenter: parent.horizontalCenter; y: 113; text: qsTr("Cloud"); color: film.mint }
            }
            Item {
                width: parent.width
                visible: film.mqtt
                Pathway { x: 158; y: 155; dx: 74; dy: 0; progress: film.t * 6; shade: film.cyan }
                Pathway { x: 328; y: 155; dx: 74; dy: 0; progress: Math.max(0, film.t * 6 - 1); shade: film.mint }
                Tile {
                    x: 238; y: 111; width: 84; height: 87
                    Repeater {
                        model: 3
                        Rectangle {
                            required property int index
                            x: 12; y: 13 + index * 22; width: 60; height: 17; radius: 4; color: "#345773"
                            Rectangle {
                                x: 7; y: 5; width: 7; height: 7; radius: 4
                                color: Math.floor(film.t * 18) % 3 === index ? film.mint : film.muted
                            }
                        }
                    }
                }
                Caption { anchors.horizontalCenter: parent.horizontalCenter; y: 204; text: qsTr("Broker") }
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
                SvgIcon {
                    x: 23; y: 21; width: 80; height: 74
                    source: "../../assets/wizard/home.svg"
                }
                Caption { anchors.horizontalCenter: parent.horizontalCenter; y: 107; text: "Home" }
            }
            Caption {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 269; color: film.pale
                text: film.mqtt ? qsTr("Both sides connect to the broker")
                    : connection.both ? (connection.remote > 0 ? qsTr("Away from home · switching to cloud")
                        : connection.failed ? qsTr("LAN unavailable") : qsTr("Trying the local network first"))
                    : film.route ? qsTr("This PC connects to your HTTPS address")
                    : qsTr("Home Assistant connects directly to this PC")
            }
        }
    }
}
