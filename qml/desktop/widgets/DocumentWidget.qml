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
            pending = backendManager.requestDocument(reference, page);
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
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceXs
        visible: !!viewer.reference
        QuietButton {
            visible: viewer.result.count > 1 && !(viewer.showingText && viewer.result.mode === "Word")
            compact: true
            objectName: "documentPrevious"
            text: "‹"
            Accessible.name: qsTr("Previous page")
            enabled: viewer.page > 0 && !viewer.pending
            onClicked: viewer.movePage(-1)
        }
        Label {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            elide: Text.ElideRight
            color: Theme.muted
            font.pixelSize: Theme.fontCaption
            text: viewer.pending ? qsTr("Loading…") : viewer.showingText && viewer.result.mode === "Word"
                ? qsTr("Word · all text") : viewer.result.count > 1
                ? qsTr("%1  %2 / %3").arg(viewer.result.mode).arg(viewer.page + 1).arg(viewer.result.count)
                : viewer.result.mode || ""
        }
        QuietButton {
            visible: viewer.result.count > 1 && !(viewer.showingText && viewer.result.mode === "Word")
            compact: true
            objectName: "documentNext"
            text: "›"
            Accessible.name: qsTr("Next page")
            enabled: viewer.page + 1 < viewer.result.count && !viewer.pending
            onClicked: viewer.movePage(1)
        }
        QuietButton {
            objectName: "documentTextMode"
            compact: true
            visible: !!viewer.result.image && !!viewer.result.text
            text: viewer.showingText ? qsTr("Page") : qsTr("Text")
            Accessible.name: viewer.showingText ? qsTr("Show page preview") : qsTr("Show selectable text")
            onClicked: {
                viewer.textOnly = !viewer.textOnly;
                viewer.saveView();
                scroll.contentItem.contentX = scroll.contentItem.contentY = 0;
            }
        }
        QuietButton { objectName: "documentZoomOut"; compact: true; glyph: "zoomOut"; Accessible.name: qsTr("Zoom out"); enabled: viewer.scaleStep > -2; onClicked: { --viewer.scaleStep; viewer.saveView(); } }
        QuietButton { objectName: "documentZoomIn"; compact: true; glyph: "zoomIn"; Accessible.name: qsTr("Zoom in"); enabled: viewer.scaleStep < 5; onClicked: { ++viewer.scaleStep; viewer.saveView(); } }
        QuietButton { objectName: "documentReload"; compact: true; glyph: "mdi:refresh"; Accessible.name: qsTr("Reload document"); enabled: !viewer.pending; onClicked: viewer.refresh() }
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
            : Math.max(1, width - 14) * (image.visible ? Math.max(1, viewer.magnification) : 1)
        contentHeight: image.visible ? image.height : body.implicitHeight * body.scale
        Image {
            id: image
            objectName: "documentImage"
            visible: !!viewer.result.image && !viewer.showingText && status !== Image.Error
            width: Math.max(1, scroll.width - 14) * viewer.magnification
            x: Math.max(0, (scroll.contentWidth - width) / 2)
            height: sourceSize.width ? width * sourceSize.height / sourceSize.width : 0
            source: viewer.showingText ? "" : viewer.result.image || ""
            cache: false
            asynchronous: true
            fillMode: Image.PreserveAspectFit
        }
        TextEdit {
            id: body
            objectName: "documentText"
            readonly property bool worksheet: viewer.result.mode === "Worksheet"
            readonly property FontMetrics metrics: FontMetrics { font: body.font }
            visible: !image.visible
            width: worksheet ? grid.width : scroll.contentWidth
            // The sheet has no wrapping. Scale its existing layout instead of
            // reshaping every row and recomputing the tab stops on each zoom.
            transformOrigin: Item.TopLeft
            scale: worksheet ? viewer.magnification : 1
            text: !visible ? "" : viewer.result.error || viewer.result.text
                || (image.status === Image.Error ? qsTr("Could not display this page. Try reloading it.")
                    : !viewer.reference ? qsTr("Choose a document or drop a file onto the grid.") : "")
            textFormat: TextEdit.PlainText
            readOnly: true
            selectByMouse: true
            // A short cell must reach the same next column as the widest cell.
            // Keep each row on one line and scroll wider sheets horizontally.
            wrapMode: worksheet ? TextEdit.NoWrap : TextEdit.Wrap
            readonly property var grid: {
                if (!worksheet) return {step: 80, width: 0};
                const measured = new Set();
                let widest = 0, columns = 1;
                for (const row of text.split("\n")) {
                    const cells = row.split("\t");
                    columns = Math.max(columns, cells.length - (row.endsWith("\t") ? 1 : 0));
                    for (const cell of cells) {
                        if (!cell || measured.has(cell)) continue;
                        measured.add(cell);
                        widest = Math.max(widest, metrics.advanceWidth(cell));
                    }
                }
                const step = Math.ceil(widest + metrics.font.pixelSize * 2);
                return {step, width: columns * step};
            }
            tabStopDistance: grid.step
            font.family: ["Text", "Worksheet"].includes(viewer.result.mode) ? "Consolas" : Theme.fontFamily
            font.pixelSize: worksheet ? Theme.fontBody : Math.round(Theme.fontBody * viewer.magnification)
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
            const file = backendManager.chooseDocument();
            if (viewer.board && id === viewer.widgetIdKey) viewer.board.attachDocument(id, file);
        }
    }
}
