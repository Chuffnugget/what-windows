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
    // Play applies only to this visible camera and its current access. A
    // stopped stream must not silently fall back to polling snapshots.
    readonly property bool manualPlayback: kind === "camera" && tile?.widgetSettings?.cameraManual === true
    readonly property string badgeStyle: {
        const style = tile?.widgetSettings?.cameraStatus?.style;
        return ["none", "hover", "hover-card"].includes(style) ? style : "overlay";
    }
    readonly property bool badgeAtBottom: tile?.widgetSettings?.cameraStatus?.position === "bottom"
    readonly property string playbackKey: manualPlayback && ready && visible
        ? identity + (stream.supported ? "|live" : "|still") : ""
    property bool playRequested: false
    readonly property bool waitingForPlay: manualPlayback && !playRequested
    onPlaybackKeyChanged: playRequested = false
    onWaitingForPlayChanged: if (waitingForPlay) reset()
    CameraStream {
        id: stream
        bridge: camera.tile?.bridge ?? null
        installation: camera.tile?.sourceBinding?.installationId ?? ""
        entityId: camera.detailEntityId
        registryId: camera.tile?.sourceBinding?.registryId ?? ""
        identity: camera.identity
        active: camera.ready && camera.visible && !camera.waitingForPlay && camera.kind === "camera" && fps > 1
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
    fetchDetails: visible && !waitingForPlay && stream.snapshots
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
    readonly property string playbackDetail: {
        if (stream.live)
            return stream.deliveryFps < 0 ? "" : qsTr("%1 FPS received").arg(stream.deliveryFps);
        if (previewFps === 1) return qsTr("1 FPS selected");
        if (!stream.supported) return qsTr("No live connection");
        if (stream.waitingForSlot) return qsTr("Stream limit");
        if (!stream.snapshots) return qsTr("Connecting…");
        switch (stream.retryReason) {
        case "busy": return qsTr("Busy");
        case "timeout": return qsTr("Stream timed out");
        case "decode": return qsTr("Decode failed");
        default: return qsTr("Stream unavailable");
        }
    }
    readonly property string playbackHint: {
        if (stream.live)
            return qsTr("Target %1 FPS. Received frames include repeated pictures.").arg(previewFps);
        if (previewFps === 1) return qsTr("This tile requests snapshots only.");
        if (!stream.supported)
            return qsTr("Live video needs WHAT integration 0.0.10+ and a local WHAT API connection.");
        if (stream.waitingForSlot)
            return qsTr("Both live streams are in use. Video will start when a slot opens.");
        if (!stream.snapshots) return qsTr("Connecting to live video…");
        return qsTr("%1. Retrying automatically.").arg(playbackDetail);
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
        id: preview
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredHeight: 80
        color: Theme.inset
        radius: Theme.cornerRadius
        HoverHandler {
            id: imageHover
            enabled: camera.badgeStyle === "hover" || camera.badgeStyle === "hover-card"
        }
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
            fillMode: camera.tile?.widgetSettings?.cameraFit === "cover" ? Image.PreserveAspectCrop
                : camera.tile?.widgetSettings?.cameraFit === "fill" ? Image.Stretch : Image.PreserveAspectFit
            clip: fillMode === Image.PreserveAspectCrop
            source: stream.image || camera.snapshot
        }
        Rectangle {
            id: badge
            objectName: "cameraPlaybackBadge"
            // Healthy live video may hide its badge. Keep snapshots,
            // interruptions and stale pictures identifiable at all times.
            readonly property bool essential: !stream.live || stale.visible
            readonly property bool placeBelow: camera.badgeAtBottom && !stale.visible
            readonly property real availableWidth: preview.width - (stopPlayback.visible ? stopPlayback.width + Theme.spaceS * 3 : 0)
            readonly property bool showDetail: !!detailLabel.text
                && modeLabel.implicitWidth + detailLabel.implicitWidth + Theme.spaceS * 4 < availableWidth
            anchors.left: parent.left
            anchors.leftMargin: Theme.spaceS
            y: placeBelow ? parent.height - height - Theme.spaceS : Theme.spaceS
            color: Qt.rgba(Theme.inset.r, Theme.inset.g, Theme.inset.b, 0.85)
            radius: Theme.spaceXs
            width: modeLabel.implicitWidth + Theme.spaceS * 2 + (showDetail ? detailLabel.implicitWidth : 0)
            height: modeLabel.implicitHeight + Theme.spaceXs
            visible: camera.kind === "camera" && frame.hasFrame && width < availableWidth
                && height + Theme.spaceS < (stale.visible ? stale.y : parent.height)
                && (essential || camera.badgeStyle === "overlay" || (imageHover.enabled && imageHover.hovered))
            PanelLabel {
                id: modeLabel
                objectName: "cameraPlaybackMode"
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceS
                anchors.verticalCenter: parent.verticalCenter
                color: stream.waitingForFrames ? Theme.warning : stream.live ? Theme.stateActive : Theme.ink
                text: stream.waitingForFrames ? qsTr("Waiting") : stream.live ? qsTr("Live") : qsTr("Snapshot")
                Accessible.description: camera.playbackHint
            }
            PanelLabel {
                id: detailLabel
                objectName: "cameraPlaybackDetail"
                anchors.left: modeLabel.right
                anchors.verticalCenter: parent.verticalCenter
                text: camera.playbackDetail ? " · " + camera.playbackDetail : ""
                visible: badge.showDetail
            }
            HoverHandler { id: modeHover }
            ToolTip.visible: modeHover.hovered
            ToolTip.delay: Theme.toolTipDelay
            ToolTip.timeout: Theme.toolTipTimeout
            ToolTip.text: camera.playbackHint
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
                visible: !camera.waitingForPlay
                text: stream.error || (!stream.snapshots ? qsTr("Connecting to live video…")
                    : camera.pending || frame.status === Image.Loading ? qsTr("Loading snapshot…")
                    : camera.message || (frame.status === Image.Error ? qsTr("The snapshot could not be decoded.") : qsTr("No snapshot available"))
                )
            }
            QuietButton {
                objectName: "cameraPlayOrRetry"
                Layout.alignment: Qt.AlignHCenter
                visible: !stream.requestId && !camera.pending && frame.status !== Image.Loading
                text: camera.waitingForPlay ? qsTr("Play") : qsTr("Retry")
                onClicked: {
                    if (!camera.waitingForPlay) camera.retryPlayback()
                    else if (camera.playbackKey) camera.playRequested = true
                }
            }
        }
        // Status changes must not resize or shift the picture.
        Rectangle {
            id: stale
            objectName: "cameraStaleNotice"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: statusRow.implicitHeight + Theme.spaceXs * 2
            visible: frame.hasFrame && (stream.live ? stream.waitingForFrames || stream.repeatedPicture
                                                    : !!camera.message || camera.unchanged)
            color: Qt.rgba(Theme.inset.r, Theme.inset.g, Theme.inset.b, 0.9)
            radius: Theme.cornerRadius
            RowLayout {
                id: statusRow
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceS
                anchors.rightMargin: Theme.spaceXs
                PanelLabel {
                    objectName: "cameraStatusMessage"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    color: stream.live && !stream.waitingForFrames ? Theme.secondary : Theme.warning
                    text: stream.waitingForFrames ? qsTr("No frames received for 3 seconds or more")
                        : stream.repeatedPicture ? qsTr("Frames arriving · Picture unchanged")
                        : camera.message ? qsTr("Last snapshot %1 · %2").arg(camera.receivedAt).arg(camera.message)
                                         : qsTr("Picture unchanged since %1").arg(camera.receivedAt)
                }
                QuietButton {
                    objectName: "cameraStatusRetry"
                    enabled: !camera.pending && (!stream.requestId || stream.live)
                    compact: true
                    text: qsTr("Retry")
                    onClicked: camera.retryPlayback()
                }
            }
        }
        QuietButton {
            id: stopPlayback
            objectName: "cameraStop"
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.spaceS
            visible: camera.manualPlayback && camera.playRequested
            compact: true
            text: qsTr("Stop")
            background: Rectangle {
                radius: Theme.spaceXs
                color: Qt.rgba(Theme.inset.r, Theme.inset.g, Theme.inset.b, 0.9)
                border.color: stopPlayback.visualFocus ? Theme.focusRing : Theme.cardEdge
            }
            onClicked: camera.playRequested = false
        }
    }
}
