import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"

DetailView {
    id: camera
    kind: tile?.displayRow?.domain === "image" ? "image" : "camera"
    intervalMs: 60000
    showStatus: false
    property string receivedAt: ""
    onDetailDataChanged: receivedAt = detailData.image ? Qt.formatTime(new Date(), "hh:mm:ss") : ""
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredHeight: 80
        color: Theme.inset
        radius: Theme.cornerRadius
        Image {
            id: frame
            anchors.fill: parent
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectFit
            source: typeof camera.detailData.image === "string" && /^data:image\/(jpeg|png|webp);base64,/.test(camera.detailData.image) ? camera.detailData.image : ""
        }
        ColumnLayout {
            anchors.centerIn: parent
            width: Math.max(0, parent.width - Theme.spaceM * 2)
            spacing: Theme.spaceXs
            visible: camera.ready && frame.status !== Image.Ready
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
    }
    RowLayout {
        objectName: "cameraStaleNotice"
        Layout.fillWidth: true
        visible: frame.status === Image.Ready && !!camera.message
        PanelLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.warning
            text: qsTr("Last snapshot %1 · %2").arg(camera.receivedAt).arg(camera.message)
        }
        QuietButton {
            enabled: !camera.pending
            text: qsTr("Retry")
            onClicked: camera.reload()
        }
    }
}
