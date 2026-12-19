import QtQuick
import QtQuick.Shapes

Item {
    id: glyph
    property string name: "add"
    property color ink: Theme.secondary
    property color fillColor: "transparent"
    property real strokeWidth: 1.6
    implicitWidth: 20
    implicitHeight: 20
    readonly property var paths: ({
            close: "M6 6l12 12M18 6L6 18",
            more: "M5 11a1 1 0 1 0 0 2 1 1 0 0 0 0-2M12 11a1 1 0 1 0 0 2 1 1 0 0 0 0-2M19 11a1 1 0 1 0 0 2 1 1 0 0 0 0-2",
            chevronDown: "M6 9l6 6 6-6",
            arrowRight: "M4 12h16m-6-6l6 6-6 6",
            star: "M12 3l2.8 5.7 6.2.9-4.5 4.4 1.1 6.2-5.6-2.9-5.6 2.9 1.1-6.2L3 9.6l6.2-.9z",
            resize: "M1.5 1.5h21v21h-21z",
            add: "M12 5v14M5 12h14",
            performance: "M3 17h3l3-10 5 14 3-10h4M3 3v18h18",
            connection: "M8 3v5m8-5v5M6 8h12v3a6 6 0 0 1-12 0zM12 17v4",
            undo: "M8 4L3 9l5 5M3 9h11a6 6 0 0 1 0 12h-2",
            home: "M3 10l9-7 9 7M5 9v11h5v-6h4v6h5V9",
            fit: "M8 3H3v5m13-5h5v5M3 16v5h5m13-5v5h-5",
            tidy: "M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z",
            profiles: "M3 7l9-4 9 4-9 4zM3 12l9 4 9-4M3 17l9 4 9-4",
            inspector: "M3 4h18v16H3zM15 4v16",
            dashboard: "M3 3h7v10H3zM14 3h7v6h-7zM3 17h7v4H3zM14 13h7v8h-7z",
            settings: "M4 6h4m4 0h8M4 12h10m4 0h2M4 18h2m4 0h10M8 3v6M14 9v6M6 15v6",
            zoomIn: "M11 4a7 7 0 1 0 0 14 7 7 0 0 0 0-14M16 16l5 5M8 11h6M11 8v6",
            zoomOut: "M11 4a7 7 0 1 0 0 14 7 7 0 0 0 0-14M16 16l5 5M8 11h6",
            jump: "M5 18V6h12M12 1l5 5-5 5",
            link: "M10 13a5 5 0 0 0 7 0l3-3a5 5 0 0 0-7-7l-2 2M14 11a5 5 0 0 0-7 0l-3 3a5 5 0 0 0 7 7l2-2"
        })
    readonly property bool mdiIcon: name.startsWith("mdi:")
    property var iconLibrary: typeof backendManager !== "undefined" ? backendManager.iconLibrary : null
    readonly property string svgPath: mdiIcon ? (iconLibrary && iconLibrary.ready ? iconLibrary.pathFor(name) : "") : paths[name] || paths.add
    Shape {
        width: 24
        height: 24
        preferredRendererType: Shape.CurveRenderer
        transform: Scale {
            xScale: glyph.width / 24
            yScale: glyph.height / 24
        }
        ShapePath {
            fillRule: glyph.mdiIcon ? ShapePath.WindingFill : ShapePath.OddEvenFill
            fillColor: glyph.mdiIcon ? glyph.ink : glyph.fillColor
            strokeColor: glyph.mdiIcon ? "transparent" : glyph.ink
            strokeWidth: glyph.mdiIcon ? 0 : glyph.strokeWidth
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: glyph.svgPath
            }
        }
    }
    Accessible.ignored: true
}
