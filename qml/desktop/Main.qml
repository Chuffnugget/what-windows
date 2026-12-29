// qml/Main.qml
import QtQuick
import QtQuick.Controls.Basic
import "controls"
import "lovelace"

ApplicationWindow {
    id: root
    readonly property alias workspaceBoard: board
    property rect mainWindowGlow: Qt.rect(0, 0, 0, 0)

    minimumWidth: 780
    minimumHeight: 520
    title: qsTr("WHAT Desktop")
    flags: Qt.FramelessWindowHint | Qt.Tool
    color: "transparent"
    background: null
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    onActiveChanged: if (!active) board.stopInteraction()

    signal closeRequested()
    signal dismissRequested()
    ProfileImportReview {}
    LovelaceEditor {
        id: lovelaceEditor
        board: root.workspaceBoard
    }
    function flushForClose() {
        return board.flushAutoSave() && backendManager.flushPendingWrites();
    }
    function snapshotForExport() {
        return board.flushAutoSave();
    }

    // ---- Quit / sequencing ----
    property bool quitting: false
    property bool savingForClose: false
    property bool introRunning: true
    property bool editAfterIntro: false

    function editLayout() {
        // The initial profile resets editing when the splash finishes.
        if (introRunning) editAfterIntro = true;
        else if (board.profileReady) board.editMode = true;
    }
    property bool introStarted: false
    property bool outroRunning: false

    function beginGracefulQuit() {
        if (quitting)
            return;
        if (!board.flushAutoSave())
            return;
        quitting = true;
        savingForClose = true;
        backendManager.requestCloseFlush();
    }

    function startOutro() {
        if (outroRunning)
            return;
        outroRunning = true;

        splash.reveal = 1.0;
        outroAnim.restart();
    }

    onClosing: function (close) {
        close.accepted = false;
        beginGracefulQuit();
    }

    Item {
        id: workspace
        // Let focused controls and popups consume Escape before the canvas.
        Keys.onEscapePressed: event => {
            if (!event.isAutoRepeat && event.modifiers === Qt.NoModifier)
                root.dismissRequested()
        }
        visible: root.visible && root.visibility !== Window.Minimized
        anchors.fill: parent
        enabled: !root.quitting && !root.introRunning
        opacity: root.outroRunning ? 0 : root.introRunning ? Math.max(0, Math.min(1, (splash.reveal - 0.82) / 0.18)) : 1
        Behavior on opacity {
            NumberAnimation {
                duration: 180
            }
        }

        AppSidebar {
            id: sidebar
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 52
            z: 40
            board: root.workspaceBoard
            onCloseDesktopRequested: root.beginGracefulQuit()
            onStudioRequested: origin => studio.begin(origin)
        }
        Item {
            id: canvasPane
            anchors.left: parent.left
            anchors.right: sidebar.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            WidgetBoard {
                id: board
                onLovelaceRequested: (mode, id, path) => lovelaceEditor.begin(mode, id, path)
                onWidgetLimitReached: (message) => root.saveError = message
                anchors.fill: parent
                deferInitialLoad: true
                inspectorGlowActive: inspector.glowActive
                inspectorGlowRect: Qt.rect(inspector.x, inspector.y, inspector.width, inspector.height)
            }
            Column {
                anchors.centerIn: parent
                width: Math.min(360, parent.width - 48)
                spacing: 16
                visible: !board.isDashboard && board.widgetCount === 0 && board._loadedAfterSplash && !board.exiting
                Text {
                    font.family: Theme.fontFamily
                    width: parent.width
                    text: board.profileReady ? qsTr("Make room for what matters") : qsTr("Desktop could not load your profile")
                    color: Theme.ink
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
                Text {
                    font.family: Theme.fontFamily
                    width: parent.width
                    text: board.profileReady ? qsTr("Add a widget, arrange your board, and keep configuration in the inspector.")
                        : backendManager.configurationReadable ? qsTr("Choose another profile or repair the file and reopen Desktop.")
                        : qsTr("Repair the global configuration and reopen Desktop to enable editing.")
                    color: Theme.muted
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.WordWrap
                    lineHeight: 1.35
                }
                ActionButton {
                    visible: backendManager.configurationReadable
                    text: board.profileReady ? qsTr("Add your first widget") : qsTr("Choose a profile")
                    glyph: board.profileReady ? "add" : "profiles"
                    primary: true
                    onClicked: board.profileReady ? sidebar.showAddMenu() : sidebar.togglePanel("profiles")
                }
                QuietButton {
                    visible: board.profileReady
                    text: qsTr("Import from Home Assistant")
                    onClicked: board.openLovelace("remote")
                }
                QuietButton {
                    visible: board.profileReady
                    text: qsTr("Import Lovelace YAML")
                    onClicked: board.openLovelace("import")
                }
            }
        }
        Item {
            anchors.fill: canvasPane
            clip: true
            z: 30
            BoardInspector {
                id: inspector
                board: root.workspaceBoard
                x: parent.width - width * reveal
                width: Math.min(344, workspace.width - sidebar.width - 24)
                height: parent.height
            }
        }
        WidgetStudio {
            id: studio
            board: root.workspaceBoard
        }
        Shortcut {
            sequence: "Ctrl+Shift+A"
            enabled: board.profileReady && !lovelaceEditor.visible && !studio.visible
            onActivated: sidebar.showAddMenu()
        }
        Shortcut {
            sequence: "Ctrl+0"
            enabled: !lovelaceEditor.visible && !studio.visible
            onActivated: board.fitToWidgets()
        }
        Shortcut {
            sequence: "Ctrl+I"
            enabled: board.profileReady && !lovelaceEditor.visible && !studio.visible
            onActivated: sidebar.togglePanel("widget")
        }
        Shortcut {
            sequence: "Escape"
            enabled: board.linkPicking
            onActivated: board.cancelLinkPick()
        }
    }

    // ---- Splash overlay (used for intro + outro) ----
    Item {
        id: splash
        anchors.fill: parent
        z: 9999
        visible: introRunning || outroRunning
        opacity: (introRunning || outroRunning) ? 1 : 0
        property real reveal: 0.0

        Behavior on opacity {
            NumberAnimation {
                duration: 280
                easing.type: Easing.InOutQuad
            }
        }
        MouseArea {
            anchors.fill: parent
        }

        Loader {
            id: splashVisuals
            objectName: "splashVisuals"
            anchors.fill: parent
            active: root.introRunning || root.outroRunning
            sourceComponent: Item {
                Item {
                    id: clipper
                    anchors.centerIn: parent
                    clip: true
                    width: Math.max(2, root.width * splash.reveal)
                    height: Math.max(2, root.height * splash.reveal)

                    Item {
                        id: content
                        width: root.width
                        height: root.height
                        x: -((root.width - clipper.width) / 2)
                        y: -((root.height - clipper.height) / 2)

                        // Keep splash always visible: ignore alpha channel from board colours
                        Rectangle {
                            anchors.fill: parent
                            color: Qt.rgba(board.gridBgColor.r, board.gridBgColor.g, board.gridBgColor.b, 1.0)
                        }

                        readonly property real dpr: (root.screen && root.screen.devicePixelRatio > 0) ? root.screen.devicePixelRatio : 1.0
                        readonly property real line: 1.0 / dpr

                        function posMod(a, m) {
                            if (m <= 0.0001)
                                return 0;
                            let r = a % m;
                            if (r < 0)
                                r += m;
                            return r;
                        }
                        function snap(v) {
                            return Math.round(v * dpr) / dpr;
                        }

                        readonly property int minorStepDev: Math.max(4, Math.round(Math.max(1, board.gridSize) * board.zoom * dpr))
                        readonly property int majorStepDev: minorStepDev * 5

                        readonly property real minor: minorStepDev / dpr
                        readonly property real major: majorStepDev / dpr

                        readonly property bool showMinor: minorStepDev >= 6
                        readonly property real minorOpacityBase: Math.max(0.0, Math.min(1.0, (minorStepDev - 6) / 10.0))

                        readonly property bool showMajor: majorStepDev >= 6
                        readonly property real majorOpacityBase: Math.max(0.0, Math.min(1.0, (majorStepDev - 6) / 14.0))

                        readonly property real gridAlpha: Math.max(0, Math.min(1, (splash.reveal - 0.18) / 0.50))
                        readonly property real minorOpacity: minorOpacityBase * gridAlpha
                        readonly property real majorOpacity: majorOpacityBase * gridAlpha

                        readonly property real oxMinor: posMod(board.offsetX, minor)
                        readonly property real oyMinor: posMod(board.offsetY, minor)
                        readonly property real oxMajor: posMod(board.offsetX, major)
                        readonly property real oyMajor: posMod(board.offsetY, major)

                        // Use board colours (RGB only), splash opacity driven by minorOpacity/majorOpacity
                        readonly property color minorCol: Qt.rgba(board.gridMinorColor.r, board.gridMinorColor.g, board.gridMinorColor.b, 1.0)
                        readonly property color majorCol: Qt.rgba(board.gridMajorColor.r, board.gridMajorColor.g, board.gridMajorColor.b, 1.0)

                        Repeater {
                            model: content.showMinor ? (Math.ceil(content.width / content.minor) + 2) : 0
                            delegate: Rectangle {
                                width: content.line
                                height: content.height
                                x: content.snap(index * content.minor - content.oxMinor)
                                y: 0
                                color: content.minorCol
                                opacity: content.minorOpacity
                            }
                        }
                        Repeater {
                            model: content.showMinor ? (Math.ceil(content.height / content.minor) + 2) : 0
                            delegate: Rectangle {
                                width: content.width
                                height: content.line
                                x: 0
                                y: content.snap(index * content.minor - content.oyMinor)
                                color: content.minorCol
                                opacity: content.minorOpacity
                            }
                        }
                        Repeater {
                            model: content.showMajor ? (Math.ceil(content.width / content.major) + 2) : 0
                            delegate: Rectangle {
                                width: content.line
                                height: content.height
                                x: content.snap(index * content.major - content.oxMajor)
                                y: 0
                                color: content.majorCol
                                opacity: content.majorOpacity
                            }
                        }
                        Repeater {
                            model: content.showMajor ? (Math.ceil(content.height / content.major) + 2) : 0
                            delegate: Rectangle {
                                width: content.width
                                height: content.line
                                x: 0
                                y: content.snap(index * content.major - content.oyMajor)
                                color: content.majorCol
                                opacity: content.majorOpacity
                            }
                        }
                    }
                }

                Item {
                    id: logoBlock
                    anchors.centerIn: parent
                    width: Math.min(parent.width * 0.85, 560)
                    height: 300

                    Column {
                        anchors.centerIn: parent
                        spacing: 18

                        WhatDesktopLogo {
                            objectName: "desktopStartupLogo"
                            width: 140
                            height: 164
                            anchors.horizontalCenter: parent.horizontalCenter
                            hoverAnimationEnabled: false
                            scale: 0.92 + Math.min(1, splash.reveal / 0.20) * 0.08
                            opacity: 0.15 + Math.min(1, splash.reveal / 0.12) * 0.85
                        }

                        Text {
                            font.family: Theme.fontFamily
                            objectName: "desktopStartupTitle"
                            text: "WHAT Desktop"
                            width: logoBlock.width
                            horizontalAlignment: Text.AlignHCenter
                            color: Theme.ink
                            font.pixelSize: 30
                            font.weight: Font.DemiBold
                            opacity: 0.15 + Math.min(1, splash.reveal / 0.12) * 0.85
                        }

                        Item {
                            id: underlineArea
                            width: Math.min(logoBlock.width * 0.75, 440)
                            height: 8
                            anchors.horizontalCenter: parent.horizontalCenter
                            clip: true
                            opacity: 0.25 + Math.min(1, (splash.reveal - 0.05) / 0.20) * 0.75

                            Rectangle {
                                anchors.fill: parent
                                radius: 4
                                color: Qt.rgba(1, 1, 1, 0.06)
                                border.width: 1
                                border.color: Qt.rgba(1, 1, 1, 0.10)
                            }

                            Rectangle {
                                id: sweep
                                y: 1
                                width: Math.max(80, underlineArea.width * 0.22)
                                height: underlineArea.height - 2
                                radius: 4
                                opacity: 0.9
                                gradient: Gradient {
                                    GradientStop {
                                        position: 0.0
                                        color: Qt.rgba(1, 1, 1, 0.00)
                                    }
                                    GradientStop {
                                        position: 0.5
                                        color: Qt.rgba(Theme.brand.r, Theme.brand.g, Theme.brand.b, 0.65)
                                    }
                                    GradientStop {
                                        position: 1.0
                                        color: Qt.rgba(1, 1, 1, 0.00)
                                    }
                                }

                                property real startX: -width
                                property real endX: underlineArea.width

                                SequentialAnimation on x {
                                    loops: Animation.Infinite
                                    NumberAnimation {
                                        from: sweep.startX
                                        to: sweep.endX
                                        duration: 980
                                        easing.type: Easing.InOutQuad
                                    }
                                    PauseAnimation {
                                        duration: 220
                                    }
                                }
                            }
                        }

                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 10
                            opacity: 0.20 + Math.min(1, (splash.reveal - 0.10) / 0.25) * 0.80

                            Repeater {
                                model: 3
                                delegate: Rectangle {
                                    width: 8
                                    height: 8
                                    radius: 4
                                    color: Theme.brand
                                    SequentialAnimation on opacity {
                                        loops: Animation.Infinite
                                        PauseAnimation {
                                            duration: index * 140
                                        }
                                        NumberAnimation {
                                            to: 1.0
                                            duration: 220
                                            easing.type: Easing.InOutQuad
                                        }
                                        NumberAnimation {
                                            to: 0.22
                                            duration: 320
                                            easing.type: Easing.InOutQuad
                                        }
                                        PauseAnimation {
                                            duration: 220
                                        }
                                    }
                                }
                            }

                            Text {
                                font.family: Theme.fontFamily
                                text: outroRunning ? "Closing" : "Loading"
                                color: Theme.muted
                                font.pixelSize: 12
                                anchors.verticalCenter: parent.verticalCenter
                                leftPadding: 10
                            }
                        }
                    }
                }
            }
        }
    }

    SequentialAnimation {
        id: introAnim
        PauseAnimation {
            duration: 160
        }
        NumberAnimation {
            target: splash
            property: "reveal"
            from: 0.0
            to: 1.0
            duration: 1100
            easing.type: Easing.InOutCubic
        }
        PauseAnimation {
            duration: 140
        }
        ScriptAction {
            script: {
                introRunning = false;

                board.loadAfterSplash();
                if (editAfterIntro) {
                    board.editMode = board.profileReady;
                    editAfterIntro = false;
                }
            }
        }
    }

    SequentialAnimation {
        id: outroAnim
        PauseAnimation {
            duration: 60
        }
        NumberAnimation {
            target: splash
            property: "reveal"
            from: 1.0
            to: 0.0
            duration: 820
            easing.type: Easing.InOutCubic
        }
        PauseAnimation {
            duration: 80
        }
        ScriptAction {
            script: {
                root.visible = false;
                root.closeRequested();
            }
        }
    }

    function startIntroOnce() {
        if (introStarted)
            return;
        introStarted = true;

        // WhatDesktop owns activation. Background opens use the same intro.
        introRunning = true;
        splash.reveal = 0.0;
        introAnim.restart();
    }

    property string saveError: backendManager.lastError
    property bool exitBlocked: false
    Timer {
        id: saveNoticeDelay
        interval: 350
        running: root.savingForClose
    }
    Rectangle {
        anchors.top: parent.top
        anchors.topMargin: 18
        anchors.horizontalCenter: parent.horizontalCenter
        z: 9999
        radius: 10
        width: savingLabel.implicitWidth + 36
        height: savingLabel.implicitHeight + 22
        color: Theme.surface
        border.color: Theme.outlineStrong
        visible: root.savingForClose && !saveNoticeDelay.running && !root.saveError.length
        Text {
            id: savingLabel
            anchors.centerIn: parent
            text: qsTr("Saving Desktop before closing…")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.ink
        }
    }
    Connections {
        target: backendManager
        function onCloseFlushFinished(saved) {
            if (!root.savingForClose)
                return;
            if (saved && board._autoSaveProfileName.length) {
                if (board.flushAutoSave()) {
                    backendManager.requestCloseFlush();
                    return;
                }
                saved = false;
            }
            root.savingForClose = false;
            if (!saved) {
                root.quitting = false;
                root.exitBlocked = true;
                return;
            }
            board.startExitSequence(() => root.startOutro());
        }
        function onPersistenceError(message) {
            root.saveError = message;
        }
    }
    Rectangle {
        z: 10000
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 24, 780)
        height: errorText.implicitHeight + 24
        color: Theme.errorSurface
        border.color: Theme.errorOutline
        visible: root.saveError.length > 0
        Text {
            font.family: Theme.fontFamily
            id: errorText
            anchors.fill: parent
            anchors.margins: 12
            text: root.exitBlocked
                ? qsTr("WHAT stayed open because Desktop could not save. Fix the problem, then try quitting again.\n%1").arg(root.saveError)
                : root.saveError
            color: Theme.error
            font.pixelSize: Theme.fontBody
            wrapMode: Text.WordWrap
        }
        TapHandler {
            onTapped: {
                root.saveError = ""
                root.exitBlocked = false
            }
        }
    }
    onVisibleChanged: if (visible) Qt.callLater(startIntroOnce)
}
