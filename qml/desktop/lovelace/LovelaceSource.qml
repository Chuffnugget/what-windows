pragma ComponentBehavior: Bound
import QtQuick

// A source may change while its original YAML is still being parsed. Never
// expose a previous profile's actions or data while its replacement loads.
QtObject {
    id: root
    property string source: ""
    property string ticket: ""
    property var result: null
    property var prepared: null
    readonly property bool busy: ticket.length > 0
    signal settled()

    onSourceChanged: {
        if (ticket) backendManager.cancelLovelaceYaml(ticket);
        ticket = "";
        // Only a matching, prevalidated card edit may skip the empty state.
        // A different source still drops all previous actions before parsing.
        const next = prepared;
        prepared = null;
        if (next && next.source === source) {
            result = next.result;
            return;
        }
        result = null;
        if (!source) return;
        const reply = backendManager.requestLovelaceYaml(source);
        if (reply.ticket) ticket = reply.ticket;
        else result = reply;
    }
    Component.onDestruction: {
        if (ticket && typeof backendManager !== "undefined" && backendManager)
            backendManager.cancelLovelaceYaml(ticket);
    }
    property Connections delivery: Connections {
        target: backendManager
        function onLovelaceParsed(id, parsed) {
            if (!root.ticket || root.ticket !== id) return;
            root.result = parsed;
            root.ticket = "";
            root.settled();
        }
    }
}
