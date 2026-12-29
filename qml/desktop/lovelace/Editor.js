.pragma library

function itemAt(document, path) {
    let value = document;
    for (const key of path) {
        if (!value || !Object.prototype.hasOwnProperty.call(value, key)) return null;
        value = value[key];
    }
    return value;
}

function view(document, index) {
    return document?.views?.[index];
}

// Raw dashboard YAML normally omits the URL path. Keep its local override in
// the WHAT profile rather than adding WHAT-specific keys to the copied YAML.
function dashboardPath(value, document) {
    const custom = typeof value === "string" ? value.trim() : "";
    const route = custom || (typeof document?.url_path === "string" ? document.url_path : "") || "lovelace";
    const match = /^\/?([a-zA-Z0-9_-]+)\/?$/.exec(route);
    return match ? match[1] : "";
}

// The local path resolves links in the copied YAML. The saved HA path
// identifies the source for refresh, including the empty default URL.
function importLinkBase(current, source, previous, sameHome) {
    return sameHome && previous?.urlPath === source.urlPath ? current : source.urlPath || "lovelace";
}

function dashboardSource(origin, previous, installationId) {
    if (origin) return origin;
    return installationId && previous?.display?.installationId === installationId
        ? previous.dashboardSource : null;
}

function sectionNames(view) {
    if (!view || !(view.sections instanceof Array)) return [];
    return Array.from(view.sections, (section, i) => section.title ||
        section.cards?.find(item => item.type === "heading")?.heading || qsTr("Section %1").arg(i + 1));
}

// Only copy the branch being changed. Other cards and templates can be
// large, and are immutable while the modal editor is open.
function copyBranch(document, path) {
    const next = Object.assign({}, document);
    let parent = next;
    for (const part of path) {
        if (!Object.prototype.hasOwnProperty.call(parent, part)) return null;
        const value = parent[part];
        if (!value || typeof value !== "object") return null;
        // QML exposes QVariantList as an array-like sequence. It may
        // pass instanceof Array while Array.isArray still returns false.
        parent[part] = value instanceof Array || Array.isArray(value)
            ? Array.from(value) : Object.assign({}, value);
        parent = parent[part];
    }
    return {next, parent};
}

function change(document, path, card, index, section) {
    const branch = copyBranch(document, path.slice(0, -1));
    if (!branch) return null;
    const {next, parent} = branch;
    if (path.length) {
        const key = path[path.length - 1];
        if (!Object.prototype.hasOwnProperty.call(parent, key)) return null;
        if (!card && Array.isArray(parent)) parent.splice(key, 1);
        else if (card) parent[key] = card;
        else return null;
    } else {
        next.views = Array.from(next.views);
        if (!next.views.length) next.views.push({title: qsTr("Home"), cards: []});
        if (!view(next, index)) return null;
        const target = Object.assign({}, view(next, index));
        next.views[index] = target;
        if (!target || ((target.type === "panel" || target.panel === true) && target.cards?.length))
            return null;
        let group = target;
        if (target.type === "sections" || (!target.type && target.sections?.length)) {
            if (!target.sections?.length) {
                // Until the first section exists the dashboard renders the view's
                // top-level cards. Move that list intact into the new grid.
                target.sections = [{type: "grid", cards: target.cards || []}];
                delete target.cards;
            }
            if (!target.sections[section]) return null;
            target.sections = Array.from(target.sections);
            group = Object.assign({}, target.sections[section]);
            target.sections[section] = group;
        }
        group.cards = Array.from(group.cards || []);
        group.cards.push(card);
    }
    return next;
}

function fields(doc) {
    if (!doc) return [];
    if (doc.views) return ["title"];
    const fields = ["type"];
    if (doc.type === "heading") fields.push("heading", "icon");
    else if (doc.type === "markdown") fields.push("title", "content");
    else if (doc.cards || doc.entities || doc.type === "conditional") fields.push("title");
    else fields.push("name", "entity", "icon");
    if (doc.title !== undefined && !fields.includes("title")) fields.push("title");
    return fields.filter(key => doc[key] === undefined || typeof doc[key] === "string");
}
