import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ".."
import "../../../controls"

DetailView {
    id: camera
    kind: tile?.displayRow?.domain === "image" ? "image" : "camera"
    readonly property int previewFps: [1, 5, 10, 15, 24, 30].includes(tile?.widgetSettings?.cameraFps)
        ? tile.widgetSettings.cameraFps : 24
    CameraStream {
        id: stream
        bridge: camera.tile?.bridge ?? null
        installation: camera.tile?.sourceBinding?.installationId ?? ""
        entityId: camera.tile?.sourceBinding?.entityId ?? ""
        registryId: camera.tile?.sourceBinding?.registryId ?? ""
        identity: camera.identity
        active: camera.ready && camera.visible && camera.kind === "camera" && fps > 1
        fps: camera.previewFps
        // If playback resumes on the retained snapshot, Qt leaves Image.source
        // untouched and won't issue another status transition for that JPEG.
        onImageChanged: {
            if (image && image === camera.snapshot && frame.status !== Image.Loading)
                decoded(frame.status === Image.Ready);
        }
        onLiveChanged: if (live) camera.reset()
        onErrorChanged: if (error) camera.reset()
    }
    onVisibleChanged: if (!visible) reset()
    readonly property bool failed: !!message || frame.status === Image.Error
    property double changedAt: 0
    readonly property double quietMs: changedAt ? Math.max(0, requestedAt - changedAt) : 0
    fetchDetails: visible && stream.snapshots
    autoRefresh: fetchDetails && !pending && frame.status !== Image.Loading
    paceRefresh: kind === "camera" && !failed
    // Leave capacity for other cards while waiting for a live slot or reconnect.
    // A cached JPEG also needs fewer refreshes than a changing picture.
    intervalMs: kind === "image" ? 60000 : failed ? 5000
        : Math.max(Math.round(1000 / Math.min(15, previewFps)),
                   stream.waitingForSlot || stream.retryDelay > 0 ? 500 : 0,
                   quietMs >= 4000 ? 1000 : quietMs >= 1000 ? 500 : 0)
    detailOptions: kind === "camera" && (unchanged || !!message || detailData.stream_frame === true)
                   ? {prefer_stream: true} : ({})
    showStatus: false
    function retryPlayback() {
        if (stream.target) stream.restart();
        else reload();
    }
    // Some camera providers return the last good JPEG on every failed capture.
    // A successful reply alone does not mean the picture has changed.
    readonly property string snapshot: typeof detailData.image === "string" && /^data:image\/(jpeg|png|webp);base64,/.test(detailData.image)
                                       ? detailData.image : ""
    property string receivedAt: ""
    property bool unchanged: false
    onSnapshotChanged: {
        changedAt = snapshot ? Date.now() : 0;
        receivedAt = snapshot ? Qt.formatTime(new Date(changedAt), "hh:mm:ss") : "";
        unchanged = false;
        if (snapshot && kind === "camera") unchangedTimer.restart();
        else unchangedTimer.stop();
    }
    Timer {
        id: unchangedTimer
        objectName: "cameraUnchangedTimer"
        interval: 8000
        onTriggered: camera.unchanged = true
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredHeight: 80
        color: Theme.inset
        radius: Theme.cornerRadius
        Image {
            id: frame
            objectName: "cameraFrame"
            anchors.fill: parent
            retainWhileLoading: true
            property bool hasFrame: false
            onStatusChanged: {
                if (status === Image.Loading) return;
                hasFrame = status === Image.Ready;
                if (status === Image.Ready || status === Image.Error) stream.decoded(hasFrame);
            }
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectFit
            source: stream.image || camera.snapshot
        }
        Rectangle {
            objectName: "cameraPlaybackBadge"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: Theme.spaceS
            color: Qt.rgba(Theme.inset.r, Theme.inset.g, Theme.inset.b, 0.85)
            radius: Theme.spaceXs
            width: modeLabel.implicitWidth + Theme.spaceS * 2
            height: modeLabel.implicitHeight + Theme.spaceXs
            visible: camera.kind === "camera" && frame.hasFrame && width < parent.width && height < parent.height
            PanelLabel {
                id: modeLabel
                objectName: "cameraPlaybackMode"
                anchors.centerIn: parent
                color: stream.live ? Theme.stateActive : Theme.ink
                text: stream.live ? qsTr("Live") : qsTr("Snapshot")
            }
            HoverHandler { id: modeHover }
            ToolTip.visible: modeHover.hovered && stream.active && !stream.live
            ToolTip.delay: Theme.toolTipDelay
            ToolTip.timeout: Theme.toolTipTimeout
            ToolTip.text: stream.supported ? qsTr("Live video unavailable. Retrying automatically.")
                : qsTr("Live video needs WHAT integration 0.0.10+ and a local WHAT API connection.")
        }
        ColumnLayout {
            anchors.centerIn: parent
            width: Math.max(0, parent.width - Theme.spaceM * 2)
            spacing: Theme.spaceXs
            visible: camera.ready && !frame.hasFrame
            Glyph {
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 26; implicitHeight: 26
                name: "mdi:camera-outline"
                ink: Theme.muted
                iconLibrary: camera.tile?.iconLibrary ?? null
            }
            PanelLabel {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: stream.error || (!stream.snapshots ? qsTr("Connecting to live video…")
                    : camera.pending || frame.status === Image.Loading ? qsTr("Loading snapshot…")
                    : camera.message || (frame.status === Image.Error ? qsTr("The snapshot could not be decoded.") : qsTr("No snapshot available"))
                )
            }
            QuietButton {
                Layout.alignment: Qt.AlignHCenter
                visible: !stream.requestId && !camera.pending && frame.status !== Image.Loading
                text: qsTr("Retry")
                onClicked: camera.retryPlayback()
            }
        }
        // Status changes must not resize or shift the picture.
        Rectangle {
            objectName: "cameraStaleNotice"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: statusRow.implicitHeight + Theme.spaceXs * 2
            visible: frame.hasFrame && (!!camera.message || camera.unchanged)
            color: Qt.rgba(Theme.inset.r, Theme.inset.g, Theme.inset.b, 0.9)
            radius: Theme.cornerRadius
            RowLayout {
                id: statusRow
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceS
                anchors.rightMargin: Theme.spaceXs
                PanelLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    color: Theme.warning
                    text: camera.message ? qsTr("Last snapshot %1 · %2").arg(camera.receivedAt).arg(camera.message)
                                         : qsTr("Picture unchanged since %1").arg(camera.receivedAt)
                }
                QuietButton {
                    enabled: !camera.pending && !stream.requestId
                    compact: true
                    text: qsTr("Retry")
                    onClicked: camera.retryPlayback()
                }
            }
        }
    }
}
