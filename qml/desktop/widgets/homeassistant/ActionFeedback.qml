import QtQuick
import "Bindings.js" as Bindings
import "controls/EntityPresentation.js" as Presentation

// A service result acknowledges dispatch. The subscription supplies the device's
// confirmed value, sometimes in several updates for the same light.
Timer {
    id: tracker
    required property var row
    required property bool online
    property var changes: []
    readonly property bool overdue: changes.some(change => change.expired)
    readonly property var light: {
        let preview = null;
        for (const change of changes) {
            if (change.light && !change.expired)
                preview = Object.assign(preview || {}, change.expected);
        }
        return preview;
    }

    function value(action, field, reported) {
        const active = changes.find(change => !change.light && !change.expired &&
            change.service === action?.id && change.field === field);
        return active ? active.expected : reported;
    }
    function matches(change) {
        if (change.light) return Bindings.lightStateMatches(change.expected, row);
        const actual = Presentation.fieldValue(row, change.field);
        return Presentation.validNumber(actual) && Math.abs(Number(actual) - change.expected) <= change.tolerance;
    }
    function remember(requestId, action, data, lamp, sliderFields) {
        const additions = [];
        if (lamp) {
            const fields = lamp.state === "off" ? [] : Object.keys(data);
            for (const field of fields.length ? fields : ["state"]) {
                const expected = {state: lamp.state};
                if (field !== "state") expected[field] = data[field];
                const key = ["rgb_color", "color_temp_kelvin"].includes(field) ? "colour" : field;
                additions.push({light: true, key, field, expected});
            }
        } else if (!action.id.startsWith("script.")) {
            // Script arguments have no corresponding state. Other actions can
            // also be write-only, so wait only for an observable reading.
            for (const field of sliderFields) {
                if (typeof data[field] !== "number" || !Presentation.validNumber(Presentation.fieldValue(row, field))) continue;
                // Devices may report a quantized volume or setpoint within one slider increment.
                const step = action.fields.find(spec => spec.name === field)?.step || 0;
                additions.push({light: false, key: action.id + "/" + field, field, expected: data[field],
                    tolerance: step / 2 + 0.000001});
            }
        }
        if (!additions.length) return false;
        const remaining = changes.filter(previous => !previous.expired && !additions.some(next =>
            next.key === previous.key || (lamp && (lamp.state === "off" || lamp.state !== previous.expected.state ||
                previous.key === "state"))));
        for (const change of additions) {
            change.id = requestId;
            change.service = action.id;
            // A rapid reversal can match a stale reading left by the previous command.
            change.skipRow = remaining.length !== changes.length && matches(change) ? row : null;
        }
        changes = remaining.concat(additions);
        return true;
    }
    function finish(requestId, ok) {
        const tracked = changes.some(change => change.id === requestId);
        if (!tracked) return false;
        const deadline = Date.now() + 5000;
        changes = ok ? changes.map(change => change.id === requestId ? Object.assign({}, change, {deadline}) : change)
                     : changes.filter(change => change.id !== requestId);
        reconcile();
        schedule();
        return true;
    }
    function schedule() {
        stop();
        const deadlines = changes.filter(change => change.deadline && !change.expired).map(change => change.deadline);
        if (deadlines.length) {
            interval = Math.max(1, Math.min(...deadlines) - Date.now());
            start();
        }
    }
    function clear() {
        stop();
        changes = [];
    }
    function reconcile() {
        if (!changes.length) return;
        if (!online || row.available !== true || !row.actions?.length ||
                (row.domain === "light" && !["on", "off"].includes(row.state))) {
            clear();
            return;
        }
        const stillWaiting = changes.filter(change => {
            if (change.deadline && change.skipRow !== row && matches(change)) return false;
            return row.actions.some(action => action.id === change.service &&
                (change.field === "state" || action.fields?.some(field => field.name === change.field)));
        });
        if (stillWaiting.length !== changes.length) {
            changes = stillWaiting;
            schedule();
        }
    }
    onRowChanged: reconcile()
    onOnlineChanged: reconcile()
    onTriggered: {
        const now = Date.now();
        const remaining = [];
        for (const change of changes) {
            if (!change.deadline || change.expired || change.deadline > now)
                remaining.push(change);
            else if (!matches(change))
                remaining.push(Object.assign({}, change, {expired: true, skipRow: null}));
        }
        changes = remaining;
        schedule();
    }
}
