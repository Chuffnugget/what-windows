import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"

DetailView {
    id: camera
    kind: tile?.displayRow?.domain === "image" ? "image" : "camera"
    // Keep one permission-checked request or decode in progress at a time.
    readonly property int previewFps: [1, 5, 10, 15].includes(tile?.widgetSettings?.cameraFps)
        ? tile.widgetSettings.cameraFps : 10
    readonly property bool failed: !!message || frame.status === Image.Error
    property double changedAt: 0
    readonly property double quietMs: changedAt ? Math.max(0, requestedAt - changedAt) : 0
    autoRefresh: visible && !pending && frame.status !== Image.Loading
    paceRefresh: kind === "camera" && !failed
    // A cached JPEG or a still scene doesn't need a full-rate stream of identical requests.
    intervalMs: kind === "image" ? 60000 : failed ? 5000
        : Math.max(Math.round(1000 / previewFps), quietMs >= 4000 ? 1000 : quietMs >= 1000 ? 500 : 0)
    detailOptions: kind === "camera" && (unchanged || !!message || detailData.stream_frame === true)
                   ? {prefer_stream: true} : ({})
    showStatus: false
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
            onStatusChanged: if (status !== Image.Loading) hasFrame = status === Image.Ready
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectFit
            source: camera.snapshot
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
                text: camera.pending || frame.status === Image.Loading ? qsTr("Loading snapshot…")
                    : camera.message || (frame.status === Image.Error ? qsTr("The snapshot could not be decoded.") : qsTr("No snapshot available"))
            }
            QuietButton {
                Layout.alignment: Qt.AlignHCenter
                visible: !camera.pending && frame.status !== Image.Loading
                text: qsTr("Retry")
                onClicked: camera.reload()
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
                    enabled: !camera.pending
                    compact: true
                    text: qsTr("Retry")
                    onClicked: camera.reload()
                }
            }
        }
    }
}
