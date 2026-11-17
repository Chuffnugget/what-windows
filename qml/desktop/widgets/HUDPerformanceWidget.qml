// qml/widgets/HUDPerformanceWidget.qml
import QtQuick
import QtQuick.Layouts
import "../controls"

Item {
    id: root
    anchors.fill: parent

    // Injected by WidgetBoard
    property var board: null

    // Injected by WidgetBoard Loader
    property string widgetIdKey: ""
    property var widgetSettings: ({})

    // ---- Counters ----
    property bool measuring: true
    readonly property bool sampling: measuring && visible
    property int displayedPresentedFrames: 0
    property int displayedRenderedFrames: 0
    property int presentedFrames: 0      // window.frameSwapped()
    property int renderedFrames: 0       // FrameAnimation ticks

    // ---- Rates ----
    property real fpsPresented: 0
    property real fpsRendered: 0

    readonly property var _win: root.Window.window

    // Count actual swaps (may be 0 on some setups/render loops)
    Connections {
        target: root.sampling ? root._win : null
        function onFrameSwapped() {
            root.presentedFrames++;
        }
    }

    // Forces continuous render so we always have a "rendered" FPS
    FrameAnimation {
        id: fa
        running: root.sampling
        onTriggered: root.renderedFrames++
    }

    // FPS calculator (1Hz)
    Timer {
        id: fpsTimer
        interval: 1000
        repeat: true
        running: root.sampling

        property double lastMs: Date.now()
        property int lastPresented: 0
        property int lastRendered: 0

        onTriggered: {
            const now = Date.now();
            const dt = Math.max(1, now - lastMs);

            const dp = root.presentedFrames - lastPresented;
            const dr = root.renderedFrames - lastRendered;

            root.fpsPresented = (dp * 1000.0) / dt;
            root.fpsRendered = (dr * 1000.0) / dt;

            root.displayedPresentedFrames = root.presentedFrames;
            root.displayedRenderedFrames = root.renderedFrames;
            lastMs = now;
            lastPresented = root.presentedFrames;
            lastRendered = root.renderedFrames;
        }
    }

    function resetCounters() {
        presentedFrames = 0;
        renderedFrames = 0;
        displayedPresentedFrames = 0;
        displayedRenderedFrames = 0;
        fpsPresented = 0;
        fpsRendered = 0;
        fpsTimer.lastMs = Date.now();
        fpsTimer.lastPresented = 0;
        fpsTimer.lastRendered = 0;
    }

    onSamplingChanged: {
        fpsTimer.lastMs = Date.now();
        fpsTimer.lastPresented = root.presentedFrames;
        fpsTimer.lastRendered = root.renderedFrames;
    }

    Component.onCompleted: {
        console.log("[HUDPerformanceWidget] onCompleted id=", widgetIdKey, "settings=", JSON.stringify(widgetSettings), "hasWin=", !!_win);
    }

    WidgetScroll {
        id: widgetScroll
        anchors.fill: parent
        ColumnLayout {
            width: widgetScroll.availableWidth - 12
            spacing: 12
            Text {
                font.family: Theme.fontFamily
                text: root.measuring ? qsTr("RENDER RATE · LIVE") : qsTr("RENDER RATE · PAUSED")
                color: Theme.muted
                font.pixelSize: Theme.fontCaption
            }
            RowLayout {
                spacing: 8
                Text {
                    font.family: Theme.fontFamily
                    text: root.fpsRendered.toFixed(1)
                    color: Theme.ink
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                }
                Text {
                    font.family: Theme.fontFamily
                    text: qsTr("FPS")
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                }
            }
            Text {
                font.family: Theme.fontFamily
                Layout.fillWidth: true
                text: qsTr("%1 ms / frame   ·   %2 presented FPS").arg(root.fpsRendered > 0 ? (1000 / root.fpsRendered).toFixed(1) : "—").arg(root.fpsPresented.toFixed(1))
                color: Theme.muted
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.WordWrap
            }
            RowLayout {
                spacing: 8
                ActionButton {
                    text: root.measuring ? qsTr("Pause") : qsTr("Resume")
                    onClicked: root.measuring = !root.measuring
                }
                ActionButton {
                    text: qsTr("Reset")
                    onClicked: root.resetCounters()
                }
            }
        }
    }
}
