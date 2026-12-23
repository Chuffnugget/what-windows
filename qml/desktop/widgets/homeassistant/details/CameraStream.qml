import QtQuick
import WHAT.Desktop

QtObject {
    id: root
    required property DesktopHomeAssistant bridge
    required property string installation
    required property string entityId
    required property string registryId
    required property bool active
    required property string identity
    required property int fps
    readonly property string target: active && supported ? JSON.stringify([identity, fps]) : ""
    readonly property bool snapshots: !target || retry.running
    property bool initialized: false
    property bool waitingForSlot: false
    property int retryDelay: 0
    property bool supported: false
    property DesktopHomeAssistant owner: null
    property string requestId: ""
    property string error: ""
    property string image: ""
    property bool decoding: false
    property bool live: false
    property bool multipleFrames: false
    property string queuedImage: ""
    property int queuedSequence: 0

    function checkSupport() {
        supported = !!installation && typeof bridge?.cameraStreaming === "function"
            && bridge.cameraStreaming(installation);
    }
    function clear() {
        waitingForSlot = false;
        const previous = requestId;
        requestId = "";
        if (previous && owner) owner.cancel(previous);
        owner = null;
        live = false;
        multipleFrames = false;
        decoding = false;
        queuedImage = "";
        queuedSequence = 0;
        image = "";
        error = "";
    }
    function restart() {
        if (!initialized) return;
        retry.stop();
        retryDelay = 0;
        clear();
        // Let the tile cancel any in-flight snapshot before opening the stream.
        if (target) Qt.callLater(startRequested);
    }
    // A card can be unloaded before the next event. Delayed signals lose
    // their handlers with the QML context, including on a mid-frame switch.
    signal startRequested()
    signal trySlotRequested()
    signal presentRequested()
    onStartRequested: start()
    onTrySlotRequested: trySlot()
    onPresentRequested: present()

    function start() {
        if (!target || !bridge || snapshots || requestId || error) return;
        owner = bridge;
        waitingForSlot = !owner.cameraSlotAvailable(installation);
        if (!waitingForSlot)
            requestId = owner.openCamera(installation, {entity_id: entityId, registry_id: registryId}, fps);
        if (!requestId) retry.restart();
    }
    function trySlot() {
        // Recheck after the cancel has gone out. Several visible tiles may
        // be waiting for one slot. Keep the others on their snapshots.
        if (!waitingForSlot || !target || !bridge || !bridge.cameraSlotAvailable(installation)) return;
        retry.stop();
        start();
    }
    function present() {
        if (!requestId || !queuedSequence || decoding) return;
        const sequence = queuedSequence;
        const next = queuedImage;
        queuedSequence = 0;
        queuedImage = "";
        owner.ackCamera(requestId, sequence);
        // Identical JPEGs produce no Image.statusChanged event.
        if (next === image) return;
        decoding = true;
        image = next;
    }
    function retryPlayback(busy) {
        // Retry a broken live feed promptly. Providers that only ever send
        // one still picture should stay on the slower snapshot schedule.
        const resume = live && multipleFrames;
        clear();
        retryDelay = busy ? Math.min(30000, retryDelay * 2 || 1500) : resume ? 1500 : 0;
        retry.restart();
    }
    function decoded(ok) {
        if (!decoding || !requestId) return;
        decoding = false;
        if (!ok) {
            retryPlayback(false);
            return;
        }
        retryDelay = 0;
        live = true;
        if (queuedSequence) Qt.callLater(presentRequested);
    }

    Component.onCompleted: {
        checkSupport();
        initialized = true;
        restart();
    }
    Component.onDestruction: clear()
    onTargetChanged: restart()
    onInstallationChanged: checkSupport()
    onBridgeChanged: {
        checkSupport();
        restart();
    }
    property Timer retry: Timer {
        objectName: "cameraStreamRetry"
        interval: root.retryDelay || 30000
        onTriggered: Qt.callLater(root.startRequested)
    }
    property Connections messages: Connections {
        target: root.bridge
        ignoreUnknownSignals: true
        function onInstallationsChanged() { root.checkSupport(); }
        function onCameraSlotReleased(installation) {
            if (root.waitingForSlot && root.installation === installation)
                Qt.callLater(root.trySlotRequested);
        }
        function onCameraFrame(requestId, sequence, image) {
            if (!root.requestId || requestId !== root.requestId || !root.target) return;
            // Decode one image at a time and discard superseded frames. Each
            // dropped frame must also release its credit on the paired route.
            if (root.queuedSequence) root.owner.ackCamera(requestId, root.queuedSequence);
            if (!root.multipleFrames && (root.queuedSequence || root.decoding || root.live))
                root.multipleFrames = true;
            root.queuedImage = image;
            root.queuedSequence = sequence;
            if (!root.decoding) Qt.callLater(root.presentRequested);
        }
        function onResult(requestId, ok, payload) {
            if (!root.requestId || requestId !== root.requestId) return;
            root.requestId = "";
            if (["stream_unavailable", "busy", "timeout"].includes(payload.code)) {
                root.retryPlayback(payload.code === "busy");
            } else {
                root.clear();
                root.error = payload.message || qsTr("Live video is unavailable.");
            }
        }
    }
}
