import QtQuick
import QtQuick.Controls.Basic

Popup {
    id: popup
    popupType: Popup.Item
    dim: false

    property bool isDropdown: false
    property bool gridGlowActive: false
    readonly property var glowBoard: gridGlowActive && parent ? parent.Window.window?.workspaceBoard ?? null : null
    readonly property var gridLightChannel: glowBoard ? (isDropdown ? glowBoard.dropdownGridGlow : glowBoard.promptGridGlow) : null
    property var registeredChannel: null

    // Qt positions the popup's visual item in the window overlay, including any edge clamping.
    readonly property Item glowSurface: glowBoard && background ? background.parent : null
    readonly property rect glowBounds: glowSurface && glowSurface.parent
        ? glowSurface.parent.mapToItem(glowBoard, glowSurface.x, glowSurface.y, glowSurface.width, glowSurface.height)
        : Qt.rect(0, 0, 0, 0)

    onAboutToShow: gridGlowActive = true
    onAboutToHide: gridGlowActive = false
    onGridLightChannelChanged: {
        if (registeredChannel)
            registeredChannel.removePopup(popup);
        registeredChannel = gridLightChannel;
        if (gridLightChannel)
            gridLightChannel.addPopup(popup);
    }
    Component.onDestruction: if (registeredChannel) registeredChannel.removePopup(popup)
}
