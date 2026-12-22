import QtQuick
import QtQuick.Controls.Basic
import "../controls"

MillisInput {
    id: polling

    ToolTip.text: "Time between collection attempts, in milliseconds. Lower values collect more often and may use more CPU. Changes save automatically."
    required property var controller
    required property string moduleKey
    objectName: moduleKey + "Polling"
    readonly property int storedValue: ["coretemp", "obs", "network"].includes(moduleKey)
        ? controller.info[moduleKey + "PollMs"]
        : moduleKey === "nvidia"
        ? controller.info.nvidiaPollMs
        : moduleKey === "hwinfo"
        ? controller.info.hwinfoCheckMs
        : controller.info.sampleSeconds * 1000
    Component.onCompleted: value = storedValue
    onStoredValueChanged: if (!activeFocus)
        value = storedValue

    // The Wizard unloads its editors on navigation. Hand off every committed
    // edit immediately and let the controller coalesce disk writes.
    onValueModified: controller.setPollingInterval(moduleKey, value)
}
