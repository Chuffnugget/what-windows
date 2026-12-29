pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: viewer
    objectName: "desktopDocumentViewer"
    property var widgetSettings: ({})
    property var board: null
    property string widgetIdKey: ""
    property bool activeOnBoard: false
    property string reference: ""
    property string pending: ""
    property var result: ({})
    property int page: 0
    property int scaleStep: 0
    property bool textOnly: false
    readonly property font worksheetFont: Qt.font({family: "Consolas", pixelSize: Theme.fontBody})
    readonly property bool showingText: textOnly && !!result.text
    readonly property real magnification: Math.pow(1.2, scaleStep)
    spacing: Theme.spaceS

    function saveView() {
        if (board && widgetIdKey && reference)
            board.patchWidgetSettings(widgetIdKey, {documentPage: page, documentScale: scaleStep, documentText: textOnly});
    }
    function movePage(delta) {
        if (pending || !result.count) return;
        page = Math.max(0, Math.min(result.count - 1, page + delta));
        saveView();
        refresh();
    }
    function cancel() {
        if (pending && backendManager) backendManager.cancelDocument(pending);
        pending = "";
    }
    function refresh() {
        cancel();
        if (activeOnBoard && reference)
            pending = backendManager.requestDocument(reference, page, worksheetFont);
    }
    onWidgetSettingsChanged: {
        // YAML editing can replace view settings without replacing the file.
        // Read the whole snapshot together and avoid reopening it for a zoom
        // or text-only change, including the echoes of saveView().
        const s = widgetSettings || {};
        const nextReference = typeof s.documentRef === "string" ? s.documentRef : "";
        const nextPage = Number.isInteger(s.documentPage) ? Math.min(1000000, Math.max(0, s.documentPage)) : 0;
        const reload = reference !== nextReference || page !== nextPage;
        reference = nextReference;
        page = nextPage;
        scaleStep = Number.isInteger(s.documentScale) ? Math.min(5, Math.max(-2, s.documentScale)) : 0;
        textOnly = s.documentText === true;
        if (reload) {
            result = {};
            refresh();
        }
    }
    onActiveOnBoardChanged: {
        if (!activeOnBoard) result = {};
        refresh();
    }
    Component.onDestruction: cancel()
    Connections {
        target: backendManager
        function onDocumentReady(request, response) {
            if (request !== viewer.pending) return;
            viewer.pending = "";
            viewer.result = response;
            if (!response.error && Number.isInteger(response.page) && response.page >= 0
                    && response.page < response.count)
                viewer.page = response.page;
            scroll.contentItem.contentY = 0;
            scroll.contentItem.contentX = 0;
        }
    }
    GridLayout {
        id: tools
        Layout.fillWidth: true
        visible: !!viewer.reference
        readonly property bool wordText: viewer.showingText && viewer.result.mode === "Word"
        readonly property bool paged: viewer.result.count > 1 && !wordText
        readonly property bool stacked: viewer.width < (paged ? 312 : 244) && (paged || modeSwitch.visible)
        columns: stacked ? 1 : 2
        rowSpacing: Theme.spaceXs
        columnSpacing: Theme.spaceXs

        RowLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: Theme.spaceXs
            QuietButton {
                visible: tools.paged
                compact: true
                objectName: "documentPrevious"
                glyph: "mdi:chevron-left"
                Accessible.name: qsTr("Previous page")
                ToolTip.text: Accessible.name
                enabled: viewer.page > 0 && !viewer.pending
                onClicked: viewer.movePage(-1)
            }
            Label {
                objectName: "documentPageCount"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                horizontalAlignment: tools.stacked && tools.paged ? Text.AlignHCenter : Text.AlignLeft
                elide: Text.ElideRight
                color: Theme.secondary
                font.pixelSize: Theme.fontCaption
                textFormat: Text.PlainText
                text: viewer.pending ? qsTr("Loading…") : tools.wordText ? qsTr("Word · all text")
                    : !tools.paged ? viewer.result.mode || ""
                    : tools.stacked ? qsTr("%1 / %2").arg(viewer.page + 1).arg(viewer.result.count)
                    : qsTr("%1  %2 / %3").arg(viewer.result.mode).arg(viewer.page + 1).arg(viewer.result.count)
                Accessible.name: tools.paged && !viewer.pending
                    ? qsTr("%1, page %2 of %3").arg(viewer.result.mode).arg(viewer.page + 1).arg(viewer.result.count)
                    : text
            }
            QuietButton {
                visible: tools.paged
                compact: true
                objectName: "documentNext"
                glyph: "mdi:chevron-right"
                Accessible.name: qsTr("Next page")
                ToolTip.text: Accessible.name
                enabled: viewer.page + 1 < viewer.result.count && !viewer.pending
                onClicked: viewer.movePage(1)
            }
        }
        RowLayout {
            Layout.fillWidth: tools.stacked
            Layout.alignment: Qt.AlignRight
            spacing: Theme.spaceXs
            QuietButton {
                id: modeSwitch
                objectName: "documentTextMode"
                compact: true
                visible: !!viewer.result.image && !!viewer.result.text
                text: viewer.showingText ? qsTr("Page") : qsTr("Text")
                Accessible.name: viewer.showingText ? qsTr("Show page preview") : qsTr("Show selectable text")
                ToolTip.text: Accessible.name
                onClicked: {
                    viewer.textOnly = !viewer.textOnly;
                    viewer.saveView();
                    scroll.contentItem.contentX = scroll.contentItem.contentY = 0;
                }
            }
            Item { visible: tools.stacked; Layout.fillWidth: true }
            QuietButton {
                objectName: "documentZoomOut"
                compact: true
                glyph: "zoomOut"
                Accessible.name: qsTr("Zoom out")
                ToolTip.text: Accessible.name
                enabled: viewer.scaleStep > -2
                onClicked: { --viewer.scaleStep; viewer.saveView(); }
            }
            QuietButton {
                objectName: "documentZoomIn"
                compact: true
                glyph: "zoomIn"
                Accessible.name: qsTr("Zoom in")
                ToolTip.text: Accessible.name
                enabled: viewer.scaleStep < 5
                onClicked: { ++viewer.scaleStep; viewer.saveView(); }
            }
            QuietButton {
                objectName: "documentReload"
                compact: true
                glyph: "mdi:refresh"
                Accessible.name: qsTr("Reload document")
                ToolTip.text: Accessible.name
                enabled: !viewer.pending
                onClicked: viewer.refresh()
            }
        }
    }
    ScrollView {
        id: scroll
        objectName: "documentScroll"
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 0
        Layout.minimumWidth: 0
        clip: true
        contentWidth: body.worksheet ? Math.max(width - 14, body.grid.width * body.scale)
            : Math.max(1, width - 14) * (picture.visible ? Math.max(1, viewer.magnification) : 1)
        readonly property Item picture: viewer.result.animated ? animation : image
        contentHeight: picture.visible ? picture.height : body.implicitHeight * body.scale
        Image {
            id: image
            objectName: "documentImage"
            visible: !!viewer.result.image && !viewer.result.animated && !viewer.showingText && status !== Image.Error
            width: Math.max(1, scroll.width - 14) * viewer.magnification
            x: Math.max(0, (scroll.contentWidth - width) / 2)
            height: sourceSize.width ? width * sourceSize.height / sourceSize.width : 0
            source: viewer.showingText || viewer.result.animated ? "" : viewer.result.image || ""
            cache: false
            asynchronous: true
            fillMode: Image.PreserveAspectFit
        }
        AnimatedImage {
            id: animation
            objectName: "documentAnimation"
            visible: !!viewer.result.animated && status !== Image.Error
            playing: visible && viewer.activeOnBoard
            width: image.width
            x: image.x
            height: sourceSize.width ? width * sourceSize.height / sourceSize.width : 0
            source: viewer.result.animated && viewer.activeOnBoard ? viewer.result.image : ""
            cache: true
            asynchronous: true
            fillMode: Image.PreserveAspectFit
        }
        TextEdit {
            id: body
            objectName: "documentText"
            readonly property bool worksheet: viewer.result.mode === "Worksheet"
            visible: !scroll.picture.visible
            width: worksheet ? grid.width : scroll.contentWidth
            // The sheet has no wrapping. Scale its existing layout instead of
            // reshaping every row and recomputing the tab stops on each zoom.
            transformOrigin: Item.TopLeft
            scale: worksheet ? viewer.magnification : 1
            text: !visible ? "" : viewer.result.error || viewer.result.text
                || (scroll.picture.status === Image.Error ? qsTr("Could not display this page. Try reloading it.")
                    : !viewer.reference ? qsTr("Choose a document or drop a file onto the grid.") : "")
            textFormat: TextEdit.PlainText
            readOnly: true
            selectByMouse: true
            // A short cell must reach the same next column as the widest cell.
            // Keep each row on one line and scroll wider sheets horizontally.
            wrapMode: worksheet ? TextEdit.NoWrap : TextEdit.Wrap
            readonly property var grid: worksheet && viewer.result.grid
                ? viewer.result.grid : {step: 80, width: Math.max(1, scroll.width - 14)}
            tabStopDistance: grid.step
            font.family: ["Text", "Worksheet"].includes(viewer.result.mode) ? viewer.worksheetFont.family : Theme.fontFamily
            font.pixelSize: worksheet ? viewer.worksheetFont.pixelSize : Math.round(Theme.fontBody * viewer.magnification)
            color: viewer.result.error ? Theme.warning : Theme.ink
            selectionColor: Theme.accent
            selectedTextColor: Theme.canvas
        }
    }
    ActionButton {
        visible: !viewer.reference || !!viewer.result.error
        text: qsTr("Choose document")
        onClicked: {
            const id = viewer.widgetIdKey;
            const target = viewer.board?.documentTarget(id);
            if (!target) return;
            const file = backendManager.chooseDocument();
            if (id === viewer.widgetIdKey) viewer.board?.attachDocument(id, file, target);
        }
    }
}
