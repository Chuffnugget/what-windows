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
    property string retryReason: ""
    property bool supported: false
    property DesktopHomeAssistant owner: null
    property string requestId: ""
    property string consumer: ""
    property int joinedAfter: 0
    property string error: ""
    property string image: ""
    property bool decoding: false
    property bool live: false
    property bool multipleFrames: false
    property string queuedImage: ""
    property int queuedSequence: 0
    // Count validated packets, including repeats and superseded frames. The
    // tile reports delivery to the client, not display or source camera FPS.
    readonly property int deliveryFps: meter.fps
    readonly property bool waitingForFrames: live && meter.emptyWindows >= 3
    readonly property bool repeatedPicture: live && meter.repeatWindows >= 8
    property Timer sample: Timer {
        id: meter
        objectName: "cameraDeliveryTimer"
        interval: 1000
        repeat: true
        running: root.live
        property double started: 0
        property int received: 0
        property int fps: -1
        property int emptyWindows: 0
        property int repeatWindows: 0
        property bool sawRepeat: false
        onRunningChanged: {
            started = running ? Date.now() : 0;
            fps = -1;
            received = emptyWindows = repeatWindows = 0;
            sawRepeat = false;
        }
        onTriggered: {
            const now = Date.now();
            const elapsed = now - started;
            fps = elapsed >= 500 && elapsed <= 30000 ? Math.round(received * 1000 / elapsed) : -1;
            started = now;
            if (!received) ++emptyWindows;
            if (sawRepeat) ++repeatWindows;
            received = 0;
            sawRepeat = false;
        }
    }

    function checkSupport() {
        supported = !!installation && typeof bridge?.cameraStreaming === "function"
            && bridge.cameraStreaming(installation);
    }
    function clear() {
        waitingForSlot = false;
        retryReason = "";
        const previous = requestId;
        const lease = consumer;
        requestId = "";
        consumer = "";
        joinedAfter = 0;
        if (previous && owner) {
            if (lease) owner.releaseCamera(previous, lease);
            else owner.cancel(previous);
        }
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
        retryReason = "";
        // A matching live stream is usable even when both source slots are full.
        const opened = owner.acquireCamera(installation, {entity_id: entityId, registry_id: registryId}, fps);
        waitingForSlot = !!opened.waiting;
        consumer = opened.consumer || "";
        joinedAfter = opened.after || 0;
        requestId = opened.id || "";
        if (!requestId) retry.restart();
    }
    function trySlot() {
        // Recheck after the cancel has gone out. Several visible tiles may
        // be waiting for one slot. Keep the others on their snapshots.
        if (!waitingForSlot || !target || !bridge) return;
        retry.stop();
        start();
    }
    function present() {
        if (!requestId || !queuedSequence || decoding) return;
        const sequence = queuedSequence;
        const next = queuedImage;
        const id = requestId;
        const lease = consumer;
        queuedSequence = 0;
        queuedImage = "";
        const source = owner;
        source.presentCameraFrame(id, lease, sequence);
        // ACK emits a synchronous request signal. A route change or a tile
        // leaving and rejoining the same source can invalidate this delivery.
        if (!target || owner !== source || requestId !== id || consumer !== lease) return;
        // Identical JPEGs produce no Image.statusChanged event.
        if (next === image) {
            meter.sawRepeat = true;
            return;
        }
        decoding = true;
        image = next;
    }
    function retryPlayback(reason) {
        // Retry a broken live feed promptly. Providers that only ever send
        // one still picture should stay on the slower snapshot schedule.
        const resume = live && multipleFrames;
        clear();
        retryReason = reason;
        retryDelay = reason === "busy" ? Math.min(30000, retryDelay * 2 || 1500) : resume ? 1500 : 0;
        retry.restart();
    }
    function decoded(ok) {
        if (!decoding || !requestId) return;
        decoding = false;
        if (!ok) {
            retryPlayback("decode");
            return;
        }
        retryDelay = 0;
        meter.sawRepeat = false;
        meter.repeatWindows = 0;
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
    }
    property Connections streamMessages: Connections {
        target: root.requestId ? root.bridge : null
        ignoreUnknownSignals: true
        function onCameraFrame(requestId, sequence, image) {
            if (!root.requestId || requestId !== root.requestId || !root.target || sequence <= root.joinedAfter) return;
            if (root.live) {
                ++meter.received;
                if (meter.emptyWindows) {
                    meter.emptyWindows = 0;
                    meter.fps = -1;
                }
            }
            // Decode one image at a time. Returning credit on replacement
            // would let a stalled set of tiles keep the provider running.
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
                root.retryPlayback(payload.code);
            } else {
                root.clear();
                root.error = payload.message || qsTr("Live video is unavailable.");
            }
        }
    }
}
