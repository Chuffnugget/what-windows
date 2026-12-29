pragma ComponentBehavior: Bound
import QtQuick

// One queue across the canvas. A dormant tab has geometry but no live
// controls, entity watches, keyboard focus or pointer handlers.
Item {
    id: cache
    visible: false
    enabled: false
    required property bool idle
    property var slots: new Map()
    property var queue: []
    // Allow 24 small branches with an average of twelve nodes each.
    property int remaining: 24 * 12
    // A conditional inside a fixed HA filter counts against both bounds.
    property int conditionalBudget: 3 * 48
    property var loading: null

    // Bound both the number of loaded trees and the size of their contents.
    // A very large or dynamic branch keeps ordinary on-demand loading.
    function weight(card, limit, depth) {
        if (limit <= 0 || depth > 16 || !card || typeof card !== "object") return limit + 1;
        let cost = 1;
        if (card.type === "custom:state-switch" || card.type === "entity-filter"
                || (card.type === "custom:auto-entities" && card.filter?.include?.[0]?.domain)
                || (card.type === "custom:device-card" && (card.device_id || card.device))
                || (card.type === "custom:volcano-hybrid-card" && card.device)) return limit + 1;
        // Button-card also nests full cards under named fields.
        const fields = card.custom_fields;
        if (fields && typeof fields === "object") {
            let count = 0;
            for (const name in fields) {
                if (++count > 48) return limit + 1;
                const child = fields[name]?.card;
                if (!child) continue;
                cost += weight(child, limit - cost, depth + 1);
                if (cost > limit) return limit + 1;
            }
        }
        // Community rows can themselves contain layouts. Count both the
        // wrappers and their descendants, just as the YAML importer does.
        // QVariantList sequences inherit Array's prototype in QML.
        for (const key of ["cards", "tabs", "sections", "entities", "chips", "buttons", "badges",
                           "cameras", "series", "slots", "stop_all_entities", "include"]) {
            const list = card[key];
            if (!(list instanceof Array)) continue;
            if (list.length > limit - cost) return limit + 1;
            for (let i = 0; i < list.length; ++i) {
                const child = list[i];
                cost += child && typeof child === "object" ? weight(child, limit - cost, depth + 1) : 1;
                if (cost > limit) return limit + 1;
            }
        }
        for (const key of ["card", "chip", "row", "head", "filter"]) {
            const child = card[key];
            if (!child) continue;
            cost += typeof child === "object" ? weight(child, limit - cost, depth + 1) : 1;
            if (cost > limit) return limit + 1;
        }
        return cost;
    }

    // Visibility can change for an entire page on the same frame. Put
    // candidates on the queue cheaply and inspect the YAML only at rest.
    function offer(slot) {
        if (slot.prepared || queue.length >= 32 || queue.includes(slot)) return;
        if (!slots.has(slot) && (slots.size >= 24 || remaining <= 0)) return;
        slot.pool = cache;
        queue.push(slot);
        schedule();
    }

    function reserve(slot) {
        if (slots.has(slot)) return true;
        if (slots.size >= 24 || remaining <= 0) return false;
        const limit = Math.min(48, remaining);
        const cost = weight(slot.entry.card, limit, 0);
        if (cost > limit) return false;
        slots.set(slot, cost);
        remaining -= cost;
        return true;
    }

    function holdConditional(card) {
        const limit = Math.min(48, conditionalBudget);
        const cost = weight(card, limit, 0);
        if (cost > limit) return 0;
        conditionalBudget -= cost;
        return cost;
    }

    function release(slot) {
        if (slots.has(slot)) {
            remaining += slots.get(slot);
            slots.delete(slot);
        }
        const index = queue.indexOf(slot);
        if (index >= 0) queue.splice(index, 1);
        slot.pool = null;
        finished(slot);
    }

    function schedule() {
        if (idle && !loading && queue.length && !timer.running) timer.start();
    }
    function finished(slot) {
        if (loading !== slot) return;
        loading = null;
        schedule();
    }

    onIdleChanged: if (idle) schedule()
    property Timer timer: Timer {
        interval: 38
        onTriggered: {
            if (!cache.idle || cache.loading) return;
            while (cache.queue.length) {
                const slot = cache.queue.shift();
                if (!slot || slot.prepared || !slot.mayPrepare || !cache.reserve(slot)) continue;
                if (slot.currentTab) {
                    slot.prepared = true;
                    continue;
                }
                cache.loading = slot;
                slot.prepared = true;
                if (slot.status !== Loader.Loading) cache.finished(slot);
                return;
            }
        }
    }
}
