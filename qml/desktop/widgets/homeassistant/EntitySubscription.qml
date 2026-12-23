import QtQuick
import "Bindings.js" as Bindings

Item {
    id: subscription
    visible: false
    property var bridge: null
    property var binding: ({})
    property bool watching: false
    property bool filterWatch: false
    readonly property string identity: binding.template ? JSON.stringify([binding.installationId, binding.template]) : JSON.stringify([Bindings.key(binding), !!binding.attribute])
    property var activeReference: ({})
    property string activeInstallation: ""
    property string activeKey: ""
    property var row: ({})
    property string handle: ""
    property bool limitReached: false
    property var owner: null
    property var updates: null
    property bool ready: false
    property bool restarting: false
    readonly property var installation: bridge ? bridge.installations.find(entry => entry.id === binding.installationId) || ({}) : ({})
    readonly property bool configured: !!installation.id && installation.enabled !== false && (!binding.template || installation.templates === true)
    readonly property bool online: installation.connected === true && installation.enabled !== false && installation.supported === true
    function stop() {
        updates = null;
        if (handle && owner) owner.unwatch(handle);
        handle = "";
        owner = null;
    }
    function restart() {
        // Evaluating the new binding can emit another change signal. Acquire a
        // single handle after initialization so a nested restart cannot leak it.
        if (!ready || restarting) return;
        restarting = true;
        try {
            // Switching between an entity's state and its attributes keeps the same
            // authenticated row. Acquire the new watch before releasing the old one.
            if (handle && owner === bridge && watching && configured && !binding.template
                    && activeInstallation === binding.installationId
                    && activeKey === owner.bindingKey(Bindings.wire(binding))) {
                const previous = handle;
                start();
                if (handle !== previous) owner.unwatch(previous);
                return;
            }
            stop();
            row = {};
            limitReached = false;
            start();
        } finally {
            restarting = false;
        }
    }
    function start() {
        if (!bridge || !watching || !configured || !binding.installationId || !(binding.entityId || binding.template)) return;
        activeInstallation = binding.installationId;
        activeReference = binding.template ? {template: binding.template} : Bindings.wire(binding);
        if (binding.attribute) activeReference.remote_attributes = true;
        if (filterWatch) activeReference.filter_watch = true;
        const attempt = bridge.watch(activeInstallation, activeReference);
        limitReached = attempt.atCapacity === true;
        if (!attempt.handle) {
            if (!limitReached)
                row = {available: false, message: attempt.message || qsTr("Check the widget binding in its properties.")};
            return;
        }
        owner = bridge;
        activeKey = owner.bindingKey(activeReference);
        handle = attempt.handle;
        updates = attempt.updates;
        refresh();
    }
    function refresh() {
        row = handle && owner ? owner.state(activeInstallation, activeReference) || ({}) : ({});
    }
    onConfiguredChanged: restart()
    onIdentityChanged: restart()
    onWatchingChanged: restart()
    onBridgeChanged: restart()
    signal retryIfWaitingRequested()
    onRetryIfWaitingRequested: retryIfWaiting()
    function retryIfWaiting() {
        if (ready && limitReached && !handle) restart();
    }
    Component.onCompleted: { ready = true; restart(); }
    Component.onDestruction: { ready = false; stop(); }
    Connections {
        target: subscription.limitReached ? subscription.bridge : null
        function onWatchCapacityAvailable(installation) {
            if (installation === subscription.activeInstallation) Qt.callLater(subscription.retryIfWaitingRequested);
        }
    }
    Connections {
        target: subscription.updates
        function onChanged() { subscription.refresh(); }
    }
}
