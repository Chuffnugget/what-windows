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
    property bool activeOnBoard: true
    property bool benchmarking: false

    // ---- Counters ----
    readonly property bool measuring: widgetSettings.measuring !== false
    readonly property bool sampling: measuring && activeOnBoard && visible && _win !== null
                                     && _win.visible && _win.visibility !== Window.Minimized
    property int displayedPresentedFrames: 0
    property int displayedRenderedFrames: 0
    property int presentedFrames: 0      // window.frameSwapped()
    property int renderedFrames: 0       // FrameAnimation ticks

    // ---- Rates ----
    property bool hasInterval: false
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

    // Passive measurement listens to actual swaps. Only an explicit benchmark drives frames.
    FrameAnimation {
        id: fa
        running: root.sampling && root.benchmarking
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
            root.hasInterval = true;
            lastMs = now;
            lastPresented = root.presentedFrames;
            lastRendered = root.renderedFrames;
        }
    }

    function resetCounters() {
        hasInterval = false;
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
        hasInterval = false;
        if (!sampling) benchmarking = false;
        fpsTimer.lastMs = Date.now();
        fpsTimer.lastPresented = root.presentedFrames;
        fpsTimer.lastRendered = root.renderedFrames;
    }

    WidgetScroll {
        id: scroll
        anchors.fill: parent
        contentHeight: metrics.implicitHeight
        ColumnLayout {
            id: metrics
            width: Math.max(0, scroll.availableWidth - (scroll.contentHeight > scroll.availableHeight ? 10 : 0))
            spacing: Theme.spaceS
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: root.hasInterval ? (root.benchmarking ? root.fpsRendered : root.fpsPresented).toFixed(1) : "—"
                    font.features: ({"tnum": 1})
                    Accessible.name: qsTr("WHAT canvas · %1 FPS").arg(text)
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: root.width < 300 ? Theme.fontReading : Theme.fontMetric
                    font.weight: Font.DemiBold
                }
                Text { text: qsTr("Canvas FPS"); color: Theme.secondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody }
                Item { Layout.fillWidth: true }
                Text {
                    text: root.benchmarking ? qsTr("Benchmark") : root.measuring ? qsTr("Passive") : qsTr("Paused")
                    color: root.measuring ? Theme.timeInk : Theme.secondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceS
                visible: root.height >= 138 || root.benchmarking
                Metric { visible: root.benchmarking; label: qsTr("Frame time"); value: root.benchmarking && root.fpsRendered > 0 ? qsTr("%1 ms").arg((1000 / root.fpsRendered).toFixed(1)) : "—" }
                Metric { label: qsTr("Presented frames"); value: root.hasInterval || root.displayedPresentedFrames > 0 ? root.displayedPresentedFrames.toString() : "—" }
            }
            GridLayout {
                columns: root.width >= 268 ? 3 : 2
                columnSpacing: Theme.spaceXs
                rowSpacing: Theme.spaceXs
                ActionButton {
                    objectName: "togglePerformanceMeasurement"
                    compact: true
                    text: root.measuring ? qsTr("Pause") : qsTr("Resume")
                    onClicked: if (root.board) root.board.patchWidgetSettings(root.widgetIdKey, {measuring: !root.measuring})
                }
                QuietButton {
                    compact: true
                    text: qsTr("Reset")
                    Accessible.name: qsTr("Reset canvas counters")
                    onClicked: root.resetCounters()
                }
                ActionButton {
                    objectName: "toggleFrameBenchmark"
                    compact: true
                    enabled: root.sampling
                    Layout.columnSpan: root.width >= 268 ? 1 : 2
                    text: root.benchmarking ? qsTr("Stop benchmark") : qsTr("Start benchmark")
                    onClicked: {
                        root.resetCounters()
                        root.benchmarking = !root.benchmarking
                    }
                }
            }
        }
    }

    component Metric: Rectangle {
        id: metric
        required property string label
        required property string value
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 42
        radius: Theme.cornerRadius
        color: Theme.field
        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceS
            anchors.verticalCenter: parent.verticalCenter
            Text { width: parent.width; text: metric.label; color: Theme.muted; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
            Text { width: parent.width; text: metric.value; color: Theme.ink; font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; elide: Text.ElideRight }
        }
    }
}
