import QtQuick
import QtQuick.Layouts
import ".."
import "../../../controls"

DetailView {
    id: camera
    kind: tile?.displayRow?.domain === "image" ? "image" : "camera"
    intervalMs: 60000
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
        PanelLabel {
            anchors.centerIn: parent
            visible: camera.ready && !camera.pending && !camera.message && (frame.status === Image.Null || frame.status === Image.Error)
            text: qsTr("No snapshot available")
        }
    }
}
