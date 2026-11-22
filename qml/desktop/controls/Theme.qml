pragma Singleton
import QtQuick

QtObject {
    id: theme
    // WHAT surfaces with one profile accent shared by all controls and feedback.
    property bool menuAnimations: typeof backendManager === "undefined" || backendManager.loadSetting("ui.menuAnimations", true)
    property Connections menuSettings: Connections {
        target: typeof backendManager !== "undefined" ? backendManager : null
        function onSettingsChanged(key, value) {
            if (key === "ui.menuAnimations" || key === "profile.current")
                theme.menuAnimations = backendManager.loadSetting("ui.menuAnimations", true);
            if (key === "ui.sidebarBgHex" || key === "ui.sidebarBgAlpha" || key === "profile.current") {
                theme.sidebarBackgroundRgb = backendManager.loadSetting("ui.sidebarBgHex", theme.sidebar);
                theme.sidebarBackgroundAlpha = backendManager.loadSetting("ui.sidebarBgAlpha", 1);
            }
        }
    }
    readonly property color canvas: "#10151e"
    readonly property color defaultBoardBackground: Qt.rgba(canvas.r, canvas.g, canvas.b, 0.6)
    readonly property color sidebar: "#131b27"
    property color sidebarBackgroundRgb: typeof backendManager === "undefined" ? sidebar : backendManager.loadSetting("ui.sidebarBgHex", sidebar)
    property real sidebarBackgroundAlpha: typeof backendManager === "undefined" ? 1 : backendManager.loadSetting("ui.sidebarBgAlpha", 1)
    readonly property color sidebarBackground: Qt.rgba(sidebarBackgroundRgb.r, sidebarBackgroundRgb.g, sidebarBackgroundRgb.b,
                                                      Math.max(0, Math.min(1, sidebarBackgroundAlpha)))
    readonly property color surface: "#111a23"
    readonly property color inset: "#0d141d"
    readonly property color field: "#111a27"
    readonly property color button: "#232a32"
    readonly property color hover: Qt.tint(theme.button, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.12))
    readonly property color pressed: Qt.tint(theme.button, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.22))
    readonly property color selected: Qt.tint(theme.surface, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.10))
    readonly property color expandedHeader: Qt.tint(theme.surface, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.07))
    readonly property color category: theme.hover
    readonly property color alternateRow: "#16212b"
    readonly property color separator: "#273343"
    readonly property color outline: "#34435a"
    readonly property color outlineStrong: "#526b80"
    readonly property color ink: "#e7edf6"
    readonly property color muted: "#8d9db2"
    readonly property color secondary: "#b5c8d8"
    readonly property color brand: Qt.tint(theme.accent, Qt.rgba(0, 0, 0, 0.18))
    readonly property color accent: typeof backendManager !== "undefined" ? backendManager.accentColor : "#1eb9e8"
    function widgetIconColor(settings) {
        const value = settings && typeof settings.iconColor === "string" ? settings.iconColor : "";
        return /^#[0-9a-f]{6}$/i.test(value) ? value : theme.accent;
    }
    readonly property color accentHover: Qt.tint(theme.accent, Qt.rgba(1, 1, 1, 0.24))
    readonly property color accentText: "#101820"
    readonly property color placement: "#f4f7fb"
    readonly property color mediaInk: "#c8adf4"
    readonly property color timeInk: "#96d5c5"
    readonly property int fontReading: 25
    function wash(ink: color): color { return Qt.tint(surface, Qt.rgba(ink.r, ink.g, ink.b, 0.15)); }
    readonly property color warning: "#e6b572"
    readonly property color error: "#ff8585"
    readonly property color errorSurface: "#35232c"
    readonly property color errorOutline: "#a65262"
    readonly property color closeHover: "#d83e50"
    readonly property color closePressed: "#b52d3d"
    readonly property int spaceXs: 4
    readonly property int cornerRadius: 8
    readonly property int spaceS: 8
    readonly property int spaceM: 12
    readonly property int spaceL: 16
    readonly property int spaceXl: 24
    readonly property int controlHeight: 36
    readonly property int compactHeight: 28
    readonly property int fontLabel: 10
    readonly property int fontSmall: 11
    readonly property int fontCaption: 12
    readonly property string fontFamily: "Segoe UI"
    readonly property int fontBody: 13
    readonly property int fontSection: 16
    readonly property int fontHeading: 20
    readonly property int fontTitle: 38
    readonly property int toolTipDelay: 600
    readonly property int toolTipTimeout: 12000
}
