pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import WHAT.Desktop
import "../controls"

Item {
    id: root
    objectName: floating ? "performanceOverlayReadings" : "hudPerformanceWidget"
    anchors.fill: parent

    property var board: null
    property string widgetIdKey: ""
    property var widgetSettings: ({})
    property bool activeOnBoard: true
    property bool floating: false
    property bool benchmarking: false
    property bool overlayPaused: false
    readonly property bool measuring: floating ? !overlayPaused : widgetSettings.measuring !== false
    readonly property var canvas: Window.window
    readonly property bool sampling: measuring && activeOnBoard && visible && !!canvas
                                     && canvas.visible && canvas.visibility !== Window.Minimized
    readonly property bool compact: width < 270
    readonly property bool detailed: floating || height >= 190
    readonly property var sample: meter.sample
    readonly property real presentedFrames: sample.frames ?? 0
    readonly property real fpsPresented: sample.fps ?? 0
    readonly property real budget: sample.hz > 0 ? 1000 / sample.hz : 0
    readonly property var timing: sample.history || ({})
    readonly property var peaks: timing.peaks || []
    readonly property string pacing: {
        if (!measuring) return qsTr("Measurement paused")
        if (!timing.count) return qsTr("Move the board or start a benchmark")
        if (!budget) return qsTr("Display rate unavailable")
        const cpu = timing.cpu > budget
        const gpu = timing.gpu > budget
        if (cpu && gpu) return qsTr("CPU and GPU times exceed budget")
        if (gpu) return qsTr("GPU time exceeds budget")
        if (cpu) return qsTr("CPU recording exceeds budget")
        if (timing.p95 > budget * 1.5) return qsTr("Uneven frame pacing")
        if (timing.peak > budget * 2) return qsTr("Occasional late frames")
        return qsTr("Steady frame pacing")
    }
    readonly property string unavailable: "—"
    function ms(value) {
        return value > 0 ? value.toFixed(value >= 100 ? 1 : 2) : unavailable
    }
    function lastMoveDetail() {
        if (!sample.lastFrames) return qsTr("Switch pages to capture the transition.")
        if (sample.lastFrames === 1) return qsTr("First frame in %1 ms").arg(ms(sample.lastFirstMs))
        const times = qsTr("First %1 ms  ·  Peak %2 ms").arg(ms(sample.lastFirstMs)).arg(ms(sample.lastWorstMs))
        return sample.lastFps > 0 && budget > 0 ? qsTr("%1  ·  ~%2 drops").arg(times).arg(sample.lastMisses) : times
    }
    function resetCounters() { meter.reset() }
    onSamplingChanged: if (!sampling) benchmarking = false

    DesktopFrameMeter {
        id: meter
        target: root.sampling ? root.canvas : null
        continuous: root.benchmarking || !!root.board?.viewAnimating
        navigating: !!root.board?.navigationRunning || !!root.board?.profileTransitionRunning
    }
    Connections {
        target: root.sampling && root.board?.pageChangeStarted ? root.board : null
        function onPageChangeStarted() { meter.beginMove() }
    }

    // Only an explicit benchmark requests continuous rendering. Count swaps
    // in both modes, even when the animation driver ticks more often.
    FrameAnimation {
        running: root.sampling && root.benchmarking
        onTriggered: root.canvas.update()
    }

    WidgetScroll {
        id: scroll
        anchors.fill: parent
        reserveResizeHandle: !root.floating
        contentHeight: metrics.implicitHeight
        ColumnLayout {
            id: metrics
            width: Math.max(0, scroll.availableWidth - (scroll.contentHeight > scroll.availableHeight ? 10 : 0))
            spacing: Theme.spaceXs
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceXs
                Reading {
                    objectName: "canvasFps"
                    text: root.sampling && root.sample.frames !== undefined ? root.fpsPresented.toFixed(1) : root.unavailable
                    Accessible.name: qsTr("WHAT canvas · %1 FPS").arg(text)
                    font.pixelSize: root.detailed ? Theme.fontMetric : Theme.fontReading
                    color: Theme.ink
                }
                Caption { text: qsTr("FPS"); color: Theme.secondary }
                Item { Layout.fillWidth: true }
                Caption {
                    objectName: "canvasMonitorRate"
                    text: root.budget ? qsTr("%1 Hz").arg(Math.round(root.sample.hz)) : ""
                }
                Rectangle {
                    implicitHeight: 21
                    implicitWidth: mode.implicitWidth + 12
                    radius: 6
                    color: Theme.wash(mode.color)
                    Caption {
                        id: mode
                        anchors.centerIn: parent
                        text: !root.measuring ? qsTr("Paused") : root.benchmarking ? qsTr("Benchmark")
                              : meter.navigating ? qsTr("Moving") : root.sample.idle ? qsTr("Idle") : qsTr("Passive")
                        color: !root.measuring ? Theme.secondary : root.benchmarking ? Theme.warning : Theme.timeInk
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceXs
                Metric {
                    objectName: "canvasFrameTime"
                    label: qsTr("Frame ms")
                    value: root.ms(root.sample.frameMs)
                    hint: qsTr("Mean time between frame submissions. Long idle gaps are excluded.")
                }
                Metric {
                    objectName: "canvasCpuTime"
                    label: qsTr("CPU ms")
                    value: root.ms(root.sample.cpuMs)
                    hint: qsTr("CPU-side elapsed time from scene synchronization through render recording. Excludes presentation.")
                }
                Metric {
                    objectName: "canvasGpuTime"
                    label: qsTr("GPU ms")
                    value: root.ms(root.sample.gpuMs)
                    hint: qsTr("GPU time from completed frames. Samples may lag the display. A dash means no timing is available.")
                }
                Metric {
                    objectName: "canvasEstimatedDrops"
                    label: root.compact ? qsTr("Drops ~") : qsTr("Est. drops")
                    value: root.sample.hasEstimate ? String(root.sample.misses) : root.unavailable
                    hint: qsTr("Estimated missed refreshes during animated moves, scrolling, zoom or a benchmark since Reset. Excludes idle time and loading waits.")
                }
            }
            RowLayout {
                visible: root.detailed || root.benchmarking || root.height >= 140
                Layout.fillWidth: true
                spacing: Theme.spaceXs
                Caption {
                    text: root.budget ? qsTr("Budget %1 ms").arg(root.ms(root.budget)) : qsTr("Budget —")
                }
                Item { Layout.fillWidth: true }
                Caption {
                    text: qsTr("Peak %1 ms").arg(root.ms(root.sample.worstMs))
                    color: root.budget > 0 && root.sample.worstMs > root.budget * 1.5 ? Theme.warning : Theme.muted
                }
            }
            Rectangle {
                id: timeline
                objectName: "canvasFrameHistory"
                Layout.fillWidth: true
                implicitHeight: 84
                visible: root.height >= 292
                color: Theme.inset
                radius: Theme.cornerRadius
                readonly property real ceiling: Math.max(1, root.budget * 2.5, root.timing.p95 || 0)
                Accessible.name: root.pacing
                Accessible.description: quantiles.text
                HoverHandler { id: chartHover }
                ToolTip.visible: chartHover.hovered
                ToolTip.delay: Theme.toolTipDelay
                ToolTip.text: qsTr("Peak frame time for each group of eight active intervals. The newest group is on the right. The line marks the display budget. CPU and GPU hints compare averages over this history.")
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Caption {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: qsTr("Frame times")
                            color: Theme.secondary
                            font.weight: Font.DemiBold
                        }
                        Caption {
                            id: quantiles
                            objectName: "canvasPercentiles"
                            text: root.timing.count ? qsTr("P95 %1  ·  P99 %2 ms").arg(root.ms(root.timing.p95)).arg(root.ms(root.timing.p99))
                                : root.unavailable
                            color: Theme.ink
                        }
                    }
                    Item {
                        id: chart
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        clip: true
                        Repeater {
                            // Keep a stable set of bars across samples. Never
                            // rebuild the scene graph for each timer tick.
                            model: timeline.visible ? 32 : 0
                            delegate: Rectangle {
                                required property int index
                                readonly property real peak: root.peaks[index + root.peaks.length - 32] ?? 0
                                x: index * chart.width / 32
                                width: Math.max(1, chart.width / 32 - 2)
                                anchors.bottom: parent.bottom
                                height: Math.max(1, chart.height * Math.min(1, peak / timeline.ceiling))
                                radius: 1
                                color: !peak ? Theme.outline : root.budget && peak >= root.budget * 1.5 ? Theme.warning : Theme.accent
                            }
                        }
                        Rectangle {
                            visible: root.budget > 0
                            y: Math.round(chart.height * (1 - root.budget / timeline.ceiling))
                            width: parent.width
                            height: 1
                            opacity: 0.7
                            color: Theme.secondary
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Caption {
                            Layout.fillWidth: true
                            text: root.pacing
                            elide: Text.ElideRight
                        }
                        Caption {
                            text: (root.timing.count || 0) > 0
                                  ? qsTr("%1 intervals").arg(root.timing.count) : ""
                        }
                    }
                }
            }
            Rectangle {
                visible: root.detailed || (root.benchmarking && root.compact)
                Layout.fillWidth: true
                implicitHeight: history.implicitHeight + 12
                radius: Theme.cornerRadius
                color: Theme.inset
                ColumnLayout {
                    id: history
                    anchors.centerIn: parent
                    width: Math.max(0, parent.width - 16)
                    spacing: 3
                    RowLayout {
                        Layout.fillWidth: true
                        Caption { text: qsTr("Last page move"); color: Theme.secondary; font.weight: Font.DemiBold }
                        Item { Layout.fillWidth: true }
                        Caption {
                            objectName: "canvasMoveFps"
                            text: root.sample.lastFps > 0 ? qsTr("%1 FPS").arg(root.sample.lastFps.toFixed(1))
                                  : root.sample.lastFrames === 1 ? qsTr("1 frame")
                                  : root.sample.lastFrames > 1 ? qsTr("%1 ms").arg(root.ms(root.sample.lastDurationMs))
                                  : root.unavailable
                            color: Theme.ink
                        }
                    }
                    Caption {
                        objectName: "canvasMoveDetail"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: root.lastMoveDetail()
                    }
                    Caption {
                        visible: root.sample.lastFrames > 0
                        Layout.fillWidth: true
                        text: qsTr("CPU %1 ms  ·  GPU %2 ms").arg(root.ms(root.sample.lastCpuMs)).arg(root.ms(root.sample.lastGpuMs))
                    }
                }
            }
            RowLayout {
                visible: root.floating || root.height >= 221
                Layout.fillWidth: true
                Caption { text: qsTr("Frames submitted") }
                Item { Layout.fillWidth: true }
                Reading { text: root.presentedFrames > 0 ? String(root.presentedFrames) : root.unavailable }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceXs
                ActionButton {
                    objectName: root.floating ? "pausePerformanceOverlay" : "togglePerformanceMeasurement"
                    compact: true
                    text: root.measuring ? qsTr("Pause") : qsTr("Resume")
                    onClicked: {
                        if (root.floating) root.overlayPaused = !root.overlayPaused
                        else if (root.board) root.board.patchWidgetSettings(root.widgetIdKey, {measuring: !root.measuring})
                    }
                }
                QuietButton {
                    objectName: root.floating ? "resetPerformanceOverlay" : "resetPerformanceWidget"
                    compact: true
                    text: qsTr("Reset")
                    Accessible.name: qsTr("Reset canvas counters")
                    onClicked: root.resetCounters()
                }
                ActionButton {
                    objectName: root.floating ? "benchmarkPerformanceOverlay" : "toggleFrameBenchmark"
                    compact: true
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    enabled: root.sampling
                    text: root.benchmarking ? qsTr("Stop") : root.compact ? qsTr("Test") : qsTr("Benchmark")
                    Accessible.name: root.benchmarking ? qsTr("Stop benchmark") : qsTr("Start benchmark")
                    ToolTip.text: qsTr("Request continuous frames until you stop the benchmark or hide this readout.")
                    onClicked: {
                        root.benchmarking = !root.benchmarking
                        if (root.benchmarking) root.resetCounters()
                    }
                }
                ActionButton {
                    objectName: "pinPerformanceOverlay"
                    visible: !root.floating
                    compact: true
                    checked: !!root.board?.performancePinned
                    text: checked ? qsTr("Unpin") : root.compact ? qsTr("Pin") : qsTr("Pin HUD")
                    Accessible.name: checked ? qsTr("Hide performance overlay") : qsTr("Pin performance overlay")
                    ToolTip.text: qsTr("Keep a separate performance readout visible across pages and profiles.")
                    onClicked: if (root.board) root.board.performancePinned = !root.board.performancePinned
                }
            }
        }
    }

    component Caption: Text {
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontCaption
        color: Theme.muted
        textFormat: Text.PlainText
        font.features: ({"tnum": 1})
    }
    component Reading: Caption {
        font.pixelSize: Theme.fontBody
        color: Theme.ink
        font.weight: Font.DemiBold
    }
    component Metric: Rectangle {
        id: metric
        required property string label
        required property string value
        required property string hint
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 41
        radius: 6
        color: Theme.inset
        Accessible.name: label + " " + value
        Accessible.description: hint
        HoverHandler { id: hover }
        ToolTip.visible: hover.hovered
        ToolTip.delay: Theme.toolTipDelay
        ToolTip.text: hint
        Column {
            anchors.centerIn: parent
            width: parent.width
            Caption {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: metric.label
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
            }
            Reading {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: metric.value
                minimumPixelSize: Theme.fontLabel
                fontSizeMode: Text.HorizontalFit
                elide: Text.ElideRight
            }
        }
    }
}
