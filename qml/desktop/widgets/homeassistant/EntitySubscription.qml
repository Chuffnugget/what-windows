import QtQuick
import "Bindings.js" as Bindings

Item {
    id: subscription
    visible: false
    property var bridge: null
    property var binding: ({})
    property bool watching: false
    readonly property string identity: binding.template ? JSON.stringify([binding.installationId, binding.template]) : Bindings.key(binding)
    property var activeReference: ({})
    property string activeInstallation: ""
    property string activeKey: ""
    property var row: ({})
    property string handle: ""
    property bool limitReached: false
    property var owner: null
    property bool ready: false
    property bool restarting: false
    readonly property var installation: bridge ? bridge.installations.find(entry => entry.id === binding.installationId) || ({}) : ({})
    readonly property bool configured: !!installation.id && installation.enabled !== false && (!binding.template || installation.templates === true)
    readonly property bool online: installation.connected === true && installation.enabled !== false && installation.supported === true
    function stop() {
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
        refresh();
    }
    function refresh() {
        row = handle && owner ? owner.state(activeInstallation, activeReference) || ({}) : ({});
    }
    onConfiguredChanged: restart()
    onIdentityChanged: restart()
    onWatchingChanged: restart()
    onBridgeChanged: restart()
    function retryIfWaiting() {
        if (ready && limitReached && !handle) restart();
    }
    Component.onCompleted: { ready = true; restart(); }
    Component.onDestruction: { ready = false; stop(); }
    Connections {
        target: subscription.limitReached ? subscription.bridge : null
        function onWatchCapacityAvailable(installation) {
            if (installation === subscription.activeInstallation) Qt.callLater(subscription.retryIfWaiting);
        }
    }
    Connections {
        target: subscription.bridge
        function onStateChanged(installation, bindingKey) {
            if (subscription.handle && installation === subscription.activeInstallation
                    && bindingKey === subscription.activeKey) subscription.refresh();
        }
    }
}
