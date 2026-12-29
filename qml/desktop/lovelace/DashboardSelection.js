.pragma library
.import "Community.js" as Community
.import "Editor.js" as Editor
.import "LeafCards.js" as Leaf
.import "LovelaceLayout.js" as Layout

function label(value) {
    return typeof value === "string" ? value.trim().slice(0, 160) : "";
}

function route(view, fallback) {
    const value = view?.path;
    return typeof value === "string" || typeof value === "number" ? String(value) : fallback;
}

function restricted(view) {
    // Mirror LovelaceDashboard.permitted. A standalone card would otherwise
    // lose the user allowlist that keeps the containing page closed.
    return view.visible !== undefined && typeof view.visible !== "boolean";
}

function isMain(view) {
    return !!view && !restricted(view) && view.visible !== false && !view.subview;
}

// Only walk actual card slots. An arbitrary mapping with a type (e.g. a
// trigger, condition, or service argument) isn't a stand-alone widget.
// The bridge already limits depth, nodes and bytes. Native QVariantLists
// pass instanceof Array even when Array.isArray() returns false.
function walk(view, index, visit, standalone = false) {
    let count = 0;
    const root = ["views", index];
    function gated(item) {
        return item?.visibility !== undefined
            && (!(item.visibility instanceof Array) || item.visibility.length > 0);
    }
    function children(list, path) {
        if (!(list instanceof Array)) return;
        for (let i = 0; i < list.length; ++i) card(list[i], path.concat(i));
    }
    function card(item, path) {
        if (!label(item?.type) || path.length > 32) return;
        ++count;
        if (visit) visit(item, path);
        // Keep a protected/conditional group importable as a whole. Never
        // offer a child that would lose its enclosing guard on the grid.
        // Count and inspect all descendants for full-dashboard imports.
        if (standalone && (gated(item) || Community.protectedButton(item)
                || item.type === "conditional" || item.type === "custom:state-switch"
                || (item.type === "custom:auto-entities" && item.show_empty === false))) return;
        children(item.cards, path.concat("cards"));
        // Dynamic filters supply their child's entity rows. The bare child
        // isn't importable on its own unless it's a self-contained layout.
        if (item.card && item.type !== "entity-filter"
                && (item.type !== "custom:auto-entities" || Community.fixedContainer(item)))
            card(item.card, path.concat("card"));
        if (item.tabs instanceof Array) {
            for (let i = 0; i < item.tabs.length; ++i)
                if (!standalone || !gated(item.tabs[i])) card(item.tabs[i]?.card, path.concat("tabs", i, "card"));
        }
        if (item.type === "custom:state-switch" && item.states && typeof item.states === "object") {
            for (const key of Object.keys(item.states)) card(item.states[key], path.concat("states", key));
        }
        const fields = item.custom_fields;
        if (["custom:button-card", "custom:button-text-card"].includes(item.type)
                && fields && typeof fields === "object") {
            for (const key of Object.keys(fields))
                if (!standalone || !gated(fields[key])) card(fields[key]?.card, path.concat("custom_fields", key, "card"));
        }
    }
    if (!standalone || !gated(view?.header)) card(view?.header?.card, root.concat("header", "card"));
    children(view?.cards, root.concat("cards"));
    if (view?.sections instanceof Array) {
        for (let i = 0; i < view.sections.length; ++i)
            if (!standalone || !gated(view.sections[i]))
                children(view.sections[i]?.cards, root.concat("sections", i, "cards"));
    }
    if (!standalone || !gated(view?.footer)) card(view?.footer?.card, root.concat("footer", "card"));
    return count;
}

function views(document) {
    if (!(document?.views instanceof Array)) return [];
    return Array.from(document.views, (view, index) => {
        const path = route(view, "");
        const sourceTitle = typeof view?.title === "string" && view.title.trim() ? view.title : "";
        return {index, path, sourceTitle, title: label(sourceTitle) || label(path) || qsTr("View %1").arg(index + 1),
            subview: !!view?.subview, hidden: view?.visible === false, restricted: !view || restricted(view),
            cardCount: walk(view, index)};
    });
}

// A display label can be translated, shortened or based on the old position.
// Persist only unambiguous source identities for automatic matching.
function tabKey(path, title) {
    if (typeof path === "string" && path) return "path:" + path;
    return typeof title === "string" && title.trim() ? "title:" + title : "";
}

function tabIndex(tabs) {
    const lookup = new Map();
    for (const row of tabs) {
        const key = tabKey(row.path, row.sourceTitle);
        if (key) lookup.set(key, lookup.has(key) ? -1 : row.index);
    }
    return lookup;
}

function origin(urlPath, tabs, selected, followAll) {
    const keep = new Set(Array.from(selected));
    if (followAll && tabs.every(row => keep.has(row.index))) return {urlPath, all:true, views:[]};
    const lookup = tabIndex(tabs);
    const views = tabs.filter(row => keep.has(row.index)).map(row => {
        const key = tabKey(row.path, row.sourceTitle);
        const unique = !!key && lookup.get(key) === row.index;
        return {path:row.path, title:row.path ? row.title : row.sourceTitle, unique};
    });
    return {urlPath, all:false, views};
}

function restore(tabs, previous) {
    if (!previous || previous.all === true)
        return {selected:tabs.map(row => row.index), all:true, missing:false};
    const lookup = tabIndex(tabs);
    const selected = new Set();
    let missing = false;
    for (const old of (previous.views instanceof Array ? previous.views : [])) {
        // Earlier versions stored display labels, including “View 2”, for
        // pathless tabs. Keep legacy paths but ask once for those labels.
        const key = old && old.unique !== false ? tabKey(old.path, old.unique === true ? old.title : "") : "";
        const index = lookup.get(key);
        if (index >= 0 && !selected.has(index)) selected.add(index);
        else missing = true;
    }
    return {selected:Array.from(selected), all:false, missing:missing || !selected.size};
}

function cards(document, viewIndex) {
    const result = [];
    if (!Number.isInteger(viewIndex) || viewIndex < 0 || !(document?.views instanceof Array)
            || viewIndex >= document.views.length) return result;
    const view = document.views[viewIndex];
    if (!view || restricted(view)) return result;
    walk(view, viewIndex, (item, path) => {
        const type = label(item.type);
        const title = label(item.title) || label(item.name) || label(item.heading) || label(item.entity) || type;
        result.push({title, type, path});
    }, true);
    return result;
}

// A card does not have a stable HA identifier. Keep its tab identity and
// exact contents only while the editor is open, separately from the profile.
function rememberCard(urlPath, tabs, path, card) {
    return {tab:origin(urlPath, tabs, [path[1]], false), slot:path.slice(2), source:JSON.stringify(card)};
}

function restoreCard(document, choices, hint) {
    // Recheck the currently importable slots so a newly guarded card or
    // a different card at the old position cannot be selected implicitly.
    return choices.findIndex(row => row.path.length === hint.slot.length + 2
        && hint.slot.every((key, i) => row.path[i + 2] === key)
        && JSON.stringify(Editor.itemAt(document, row.path)) === hint.source);
}

function compatibility(document) {
    const unsupported = new Set();
    let standaloneTemplate = false;
    function inspect(card) {
        // Decluttering and streamline are expanded by the C++ dashboard
        // reader, before these same adapters run on the rendered views.
        if (["custom:decluttering-card", "custom:streamline-card"].includes(card.type)) {
            if (!document.views) standaloneTemplate = true;
            return;
        }
        try {
            const adapted = Community.adapt(card);
            if (["community-entities", "desktop-clock", "state-choice"].includes(adapted.type)
                    || Layout.container(adapted, false) || Leaf.kind(adapted) !== "unsupported") return;
        } catch (error) {
            // A malformed community card should not block import of the other cards.
        }
        unsupported.add(label(card.type));
    }
    if (document.views instanceof Array)
        document.views.forEach((view, i) => walk(view, i, inspect));
    else
        walk({cards: [document]}, 0, inspect);
    const warnings = [];
    if (unsupported.size) {
        const names = Array.from(unsupported).slice(0, 4).join(", ") + (unsupported.size > 4 ? "…" : "");
        warnings.push(qsTr("WHAT shows placeholders for %1.").arg(names));
    }
    if (standaloneTemplate)
        warnings.push(qsTr("Import the whole dashboard to include the card’s template definitions."));
    return warnings;
}

function missingLinks(selected, original, keep, dashboardPath) {
    const base = Editor.dashboardPath(dashboardPath, original);
    const routes = new Map();
    const home = original.views.findIndex(isMain);
    original.views.forEach((view, i) => {
        const path = route(view, String(i));
        if (view && !restricted(view) && !routes.has(path)) routes.set(path, i);
    });
    function dropped(value) {
        if (typeof value !== "string" || /^(?:[a-z]+:|\/\/)/i.test(value)) return false;
        let path = value.split(/[?#]/)[0].replace(/\/$/, "");
        if (base && path === "/" + base) return home >= 0 && !keep.has(home);
        if (base && path.startsWith("/" + base + "/")) path = path.slice(base.length + 2);
        else if (base && path.startsWith(base + "/")) path = path.slice(base.length + 1);
        else if (path.startsWith("./")) path = path.slice(2);
        return !!path && routes.has(path) && !keep.has(routes.get(path));
    }
    function scan(value, depth) {
        if (depth >= 32 || !value || typeof value !== "object") return false;
        if (value instanceof Array) return value.some(item => scan(item, depth + 1));
        if (dropped(value.navigation_path) || dropped(value.back_path)) return true;
        return Object.keys(value).some(key => scan(value[key], depth + 1));
    }
    return scan(selected, 0);
}

function select(document, indices, cardPath, dashboardPath) {
    const fail = error => ({document:null, warnings:[], error});
    const source = document?.views;
    if (!(source instanceof Array) || !source.length)
        return fail(qsTr("This dashboard has no saved views to import."));
    if (cardPath != null && !(cardPath instanceof Array))
        return fail(qsTr("Choose a card from the dashboard."));
    if (cardPath?.length) {
        const valid = cardPath.length <= 32 && cards(document, cardPath[1]).some(row =>
            row.path.length === cardPath.length && row.path.every((key, i) => key === cardPath[i]));
        const card = valid ? Editor.itemAt(document, cardPath) : null;
        if (!card || card.views !== undefined)
            return fail(qsTr("Choose a card from the dashboard."));
        const warnings = compatibility(card);
        if (missingLinks(card, document, new Set(), dashboardPath))
            warnings.unshift(qsTr("Import the linked views together to keep this card’s navigation working."));
        return {document:card, warnings, error:""};
    }

    if (!(indices instanceof Array) || !indices.length)
        return fail(qsTr("Choose at least one view."));
    const keep = new Set(Array.from(indices));
    for (const i of keep) {
        if (!Number.isInteger(i) || i < 0 || i >= source.length || !source[i]
                || typeof source[i] !== "object" || source[i] instanceof Array)
            return fail(qsTr("A selected view is invalid. Refresh the dashboard and choose again."));
    }
    const selected = [];
    source.forEach((view, i) => {
        if (!keep.has(i)) return;
        // A pathless HA view uses its original index as its URL. Keeping that
        // slug prevents a link to an omitted page from opening another page.
        selected.push(view.path == null && i !== selected.length
            ? Object.assign(Object.create(null), view, {path:String(i)}) : view);
    });
    if (!selected.some(isMain))
        return fail(qsTr("Include a visible main view so you can open this dashboard in WHAT."));
    const partial = selected.length !== source.length;
    const result = partial ? Object.assign(Object.create(null), document, {views:selected}) : document;
    const warnings = compatibility(result);
    if (partial && missingLinks(result, document, keep, dashboardPath))
        warnings.unshift(qsTr("Some links point to views you left out. Include those views to use their links."));
    return {document:result, warnings, error:""};
}
