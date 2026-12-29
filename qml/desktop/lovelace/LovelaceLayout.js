.pragma library

function array(value) {
    // Restored QVariantLists are QML sequences with Array's prototype.
    return value instanceof Array ? Array.from(value) : [];
}

function object(value) {
    return value && typeof value === "object" && !(value instanceof Array) ? value : {};
}

function container(card, section) {
    if (section) return "section";
    switch (card.type) {
    case "horizontal-layout": case "vertical-layout": case "grid-layout": case "masonry":
    case "expandable": case "tabs": case "slides":
    case "vertical-stack": case "horizontal-stack": case "grid": case "conditional":
    case "entities": case "glance": return card.type;
    case "heading":
        if (card.badges instanceof Array && card.badges.length) return "heading-badges";
        break;
    case "entity-filter": {
        const type = card.card?.type || "entities";
        if (["entities", "glance"].includes(type)) return type;
        if (type === "picture-glance") return "picture";
        break;
    }
    case "picture-glance":
        if (array(card.entities).length) return "picture";
        break;
    case "calendar":
        if (card.entity === undefined && array(card.entities).length) return "graphs";
    }
    return "";
}

function entityRow(raw) {
    const row = typeof raw === "string" ? {entity: raw} : object(raw);
    switch (row.type) {
    case "conditional":
        return Object.assign({}, row, {card: row.row, _whatCompact: true});
    case "section":
        return {type: "heading", heading: row.label || "", icon: row.icon};
    case "divider": return row;
    default:
        return Object.assign({}, row, {type: row.type && row.type !== "attribute" ? row.type : "entity", _whatCompact: true});
    }
}

function headingBadge(raw) {
    const badge = entityRow(raw);
    const compact = {_whatCompact: true, _whatHeadingBadge: true, badges: undefined};
    if (badge.type === "button")
        return Object.assign({}, badge, compact, {type: "heading", heading: badge.text || "",
            heading_style: "subtitle", show_icon: !!badge.icon, show_state: false});
    if (badge.type !== "entity") return {type: "unsupported-heading-badge"};
    return Object.assign({tap_action: {action: "none"}, hold_action: {action: "none"},
        double_tap_action: {action: "none"}}, badge, compact, {show_name: false,
        show_state: badge.show_state ?? (badge.show_icon === false)});
}

function filterConditions(source, row) {
    // In entity filters, conditions without an entity apply to the current row.
    function scoped(condition) {
        const rule = object(condition);
        if (["and", "or", "not"].includes(rule.condition))
            return Object.assign({}, rule, {conditions: list(rule.conditions).map(scoped)});
        if (rule.entity_id !== undefined || rule.entity !== undefined) return rule;
        return Object.assign({entity: row.entity}, rule);
    }
    const useRow = row.conditions !== undefined || row.state_filter !== undefined;
    const options = useRow ? row : source;
    const rules = array(options.conditions).map(scoped);
    if (options.conditions === undefined) {
        const legacy = array(options.state_filter).map(value => {
            if (typeof value === "string" || typeof value === "number")
                return {entity: row.entity, condition: "legacy", operator: "==", value};
            if (!value || value.value === undefined) return null;
            return {entity: row.entity, condition: "legacy", attribute: value.attribute,
                    operator: value.operator, value: value.value};
        });
        // A one-value filter already has a complete predicate. Avoid
        // walking a one-element OR for every entity in every state batch.
        if (legacy.length === 1) rules.push(legacy[0]);
        else if (legacy.length) rules.push({condition: "or", conditions: legacy});
    }
    const visibility = row.visibility === undefined ? [] :
        row.visibility instanceof Array ? array(row.visibility) : [null];
    return visibility.concat(rules.length ? rules : [null]);
}

// Keep the source coordinates intact. Flattened graph series and entity rows edit
// the original card, so edits never replace a scalar entity ID with a synthetic card.
function entries(mode, source, path, selected) {
    if (mode === "tabs") {
        const card = source.tabs?.[selected]?.card;
        return card ? [{card, path: path.concat("tabs", selected, "card")}] : [];
    }
    if (mode === "slides") {
        const card = source.cards?.[selected];
        return card ? [{card, path: path.concat("cards", selected)}] : [];
    }
    if (mode === "expandable" && selected < 0) return [];
    if (mode === "header" || mode === "footer") {
        const card = source[mode]?.card;
        return card ? [{card, path: path.concat(mode, "card")}] : [];
    }
    if (mode === "conditional") {
        if (!source.card) return [];
        return [{card: source.type === "conditional" && source.row !== undefined
                      ? entityRow(source.row) : source.card, path: []}];
    }
    if (mode === "badges")
        return array(source.badges).map(raw => ({card: entityRow(raw), path: []}));
    if (mode === "heading-badges") {
        const heading = Object.assign({}, source, {badges: undefined, visibility: undefined});
        return [{card: heading, path: []}].concat(array(source.badges).map(raw =>
            ({card: headingBadge(raw), path: []})));
    }
    if (mode === "sections")
        return array(source.sections).map((section, index) =>
            ({card: object(section), section: true, path: path.concat("sections", index)}));
    if (["entities", "glance", "graphs", "picture"].includes(mode)) {
        const filter = source.type === "entity-filter";
        const options = filter ? object(source.card) : source;
        const entries = array(source.entities).map(raw => {
            const row = entityRow(raw);
            if (mode === "graphs") {
                return {card: Object.assign({}, source, {entities: undefined, title: undefined,
                            visibility: undefined, entity: row.entity, name: row.name,
                            precision: row.precision ?? row.decimals ?? source.precision ?? source.decimals}), path: []};
            }
            const card = mode === "glance" ? Object.assign({}, row,
                        {show_name: options.show_name, show_icon: options.show_icon,
                         show_state: options.show_state,
                         precision: row.precision ?? row.decimals ?? options.precision ?? options.decimals}) : row;
            if (!filter) return {card, path: []};
            return {card: Object.assign({}, card, {visibility: undefined}),
                    conditions: filterConditions(source, row), path: []};
        });
        if (mode === "picture")
            entries.unshift({card: Object.assign({}, options,
                {entities: undefined, title: undefined, visibility: undefined}), path: []});
        return entries;
    }
    const clear = mode === "expandable" && source["clear-children"] === true;
    const cards = array(source.cards);
    return (mode === "panel" ? cards.slice(0, 1) : cards).map((card, index) =>
        ({card: clear ? Object.assign({}, object(card), {_whatClear:true}) : object(card),
          path: source._whatDerived ? [] : path.concat("cards", index)}));
}

function pixels(value, fallback, maximum) {
    const m = /^(\d+(?:\.\d+)?)(?:px)?$/.exec(String(value ?? "").trim());
    return m ? Math.min(maximum, Math.round(Number(m[1]))) : fallback;
}

// Safe CSS shorthand for layout cards. Never evaluate CSS expressions.
function padding(value) {
    const parts = String(value ?? "").trim().split(/\s+/).slice(0, 4).map(v => pixels(v, 0, 80));
    const [top, right = top, bottom = top, left = right] = parts;
    return {top, right, bottom, left};
}

function bounded(value, fallback, maximum) {
    return Number.isInteger(value) && value > 0 ? Math.min(value, maximum) : fallback;
}

// Widths must not depend on measured heights. A wrapping text card may request
// another layout after a resize, but it must never change its own column width.
function tracks(mode, source, items, width, gap) {
    if (mode === "horizontal-stack" && source._whatChips === true) {
        // Keep chip widths independent of the live text. A state update
        // must not move the neighbouring buttons under the pointer.
        const small = source.chip_size === "small";
        const cells = items.map(entry => {
            const card = entry.card?.type === "conditional" ? entry.card.card : entry.card;
            const compact = card?.show_name === false && card?.show_state === false;
            const preferred = compact ? (small ? 42 : 54) : (small ? 126 : 158);
            return {width: Math.max(0, Math.min(width, preferred))};
        });
        return {chips:true, alignment:source.alignment, width, cells};
    }
    const fit = minimum => Math.max(1, Math.floor((width + gap) / (minimum + gap)));
    let count = 1;
    switch (mode) {
    case "horizontal-layout": case "vertical-layout": case "grid-layout": {
        const options = object(source.layout);
        const template = String(options["grid-template-columns"] || "").trim();
        const repeat = /^repeat\(\s*(\d+)\s*,/.exec(template);
        const explicit = repeat ? Number(repeat[1]) : template ? template.split(/\s+/).length : 0;
        const columns = bounded(options.max_cols ?? source.max_cols, 4, 12);
        const minimum = Math.max(120, pixels(options.width ?? source.width, 300, 2400));
        count = mode === "grid-layout" && explicit
            ? Math.min(fit(110), bounded(explicit, columns, 24))
            : Math.min(fit(minimum), columns, Math.max(1, items.length));
        break;
    }
    case "sections": count = Math.min(fit(330), bounded(source.max_columns, 4, 12)); break;
    case "masonry": count = Math.min(fit(330), bounded(source.max_columns, 8, 12), Math.max(1, items.length)); break;
    case "section": count = 12 * Math.min(fit(330), bounded(source.column_span, 1, 12)); break;
    case "grid": count = Math.min(fit(110), bounded(source.columns, 3, 24)); break;
    case "glance": count = Math.min(fit(120), bounded(source.type === "entity-filter" ? source.card?.columns : source.columns, 5, 24), Math.max(1, items.length)); break;
    case "horizontal-stack": count = Math.min(fit(110), Math.max(1, items.length)); break;
    case "badges": count = fit(170); break;
    case "heading-badges": count = fit(120); break;
    case "sidebar": count = width >= 660 ? 3 : 1; break;
    }
    const unit = (width + gap) / count;
    // Button-card's named fields have fixed positions, even if a conditional
    // child is hidden. On narrow boards keep the standard wrapping layout.
    const weights = source._whatButtonColumns;
    if (mode === "horizontal-stack" && count === items.length && count <= 8
            && Array.isArray(weights) && weights.length === count
            && weights.every(n => Number.isFinite(n) && n > 0 && n < 1000)) {
        const available = Math.floor(width) - (count - 1) * gap;
        const total = weights.reduce((a,b) => a + b,0);
        let sum = 0, edge = 0;
        const weighted = weights.map((weight, index) => {
            const start = edge;
            sum += weight;
            edge = Math.round(available * (sum / total));
            return {x:start + index * gap, width:edge - start, span:1, minimum:0};
        });
        if (weighted.every(cell => cell.width >= 44)) return {unit, count, cells:weighted};
    }
    const cells = items.map((entry, index) => {
        const card = entry.card;
        let span = 1;
        let minimum = 0;
        if (mode === "section") {
            const options = object(card.grid_options);
            const size = card.type === "tile" && width >= 300 ? 6 : 12;
            span = options.columns === "full" ? count : bounded(options.columns, size, count);
            minimum = Math.max(0, bounded(options.rows, 0, 100) * (56 + gap) - gap);
        } else if (mode === "sections") {
            span = bounded(card.column_span, 1, count);
        } else if (mode === "heading-badges" && index === 0) {
            span = items.length > count ? count : count - items.length + 1;
        } else if (mode === "sidebar" && count === 3 && card.view_layout?.position !== "sidebar") {
            span = 2;
        }
        const cellWidth = Math.max(0, Math.floor(unit * span - gap));
        if (mode === "grid" && source.square !== false) minimum = cellWidth;
        const column = bounded(card.view_layout?.column, 0, count);
        return {width: cellWidth, span, minimum, column, split: card.type === "custom:layout-break"};
    });
    return {unit, count, cells, rtl: source.layout?.rtl === true};
}

function placeChips(tracks, heights, gap) {
    let y = 0, used = 0, tallest = 0;
    const row = [], boxes = [];
    function finish() {
        if (!row.length) return;
        const free = Math.max(0, tracks.width - used);
        const step = tracks.alignment === "justify" && row.length > 1 ? free / (row.length - 1) : 0;
        let x = tracks.alignment === "end" ? free : tracks.alignment === "center" ? free / 2 : 0;
        for (const i of row) {
            boxes[i] = {x:Math.round(x), y, height:Math.ceil(heights[i])};
            x += tracks.cells[i].width + gap + step;
        }
        y += tallest + gap;
        row.length = 0;
        used = tallest = 0;
    }
    for (let i = 0; i < heights.length; ++i) {
        boxes.push({x:0, y, height:0});
        if (!heights[i] || !tracks.cells[i]) continue;
        const w = tracks.cells[i].width;
        if (row.length && used + gap + w > tracks.width) finish();
        used += (row.length ? gap : 0) + w;
        tallest = Math.max(tallest, Math.ceil(heights[i]));
        row.push(i);
    }
    finish();
    return {boxes, height:Math.max(0, y - gap)};
}

function place(mode, tracks, heights, gap, dense) {
    if (tracks.chips) return placeChips(tracks, heights, gap);
    const bottoms = Array(tracks.count).fill(0);
    let cursor = 0;
    const boxes = heights.map((height, index) => {
        const cell = tracks.cells[index];
        if (cell?.split && mode === "vertical-layout") {
            cursor = Math.min(cursor + 1, tracks.count - 1);
            return {x: 0, y: 0, height: 0};
        }
        if (!height || !cell) return {x: 0, y: Math.min(...bottoms), height: 0};
        let column = 0;
        let y = 0;
        if (mode === "horizontal-layout" || mode === "vertical-layout") {
            column = cell.column ? cell.column - 1 : cursor;
            cursor = mode === "horizontal-layout" ? (column + 1) % tracks.count : column;
            if (tracks.rtl) column = tracks.count - column - 1;
            y = bottoms[column];
        } else if (mode === "masonry" || (mode === "sections" && dense)) {
            y = Infinity;
            for (let start = 0; start <= tracks.count - cell.span; ++start) {
                const bottom = Math.max(...bottoms.slice(start, start + cell.span));
                if (bottom < y) { column = start; y = bottom; }
            }
        } else if (mode === "sidebar" && tracks.count === 3) {
            column = cell.span === 1 ? 2 : 0;
            y = bottoms[column];
        } else {
            if (cursor + cell.span > tracks.count) {
                cursor = 0;
                bottoms.fill(Math.max(...bottoms));
            }
            column = cursor;
            y = bottoms[column];
            cursor += cell.span;
        }
        height = Math.ceil(Math.max(height, cell.minimum));
        bottoms.fill(y + height + gap, column, column + cell.span);
        return {x: cell.x ?? Math.round(column * tracks.unit), y, height};
    });
    return {boxes, height: Math.max(0, Math.max(...bottoms) - gap)};
}

function list(value) {
    return value instanceof Array ? Array.from(value) : value == null ? [] : [value];
}

// Decimal strings such as "18.5" are literal states or thresholds, not IDs.
function entityReference(value) {
    return typeof value === "string" && /^[a-z][a-z0-9_]*\.[a-z0-9_]+$/.test(value);
}

function subjects(rule) {
    if (rule.entity_id !== undefined && rule.entity !== undefined) return [];
    return list(rule.entity_id === undefined ? rule.entity : rule.entity_id);
}

function filterPageSize(source, limit) {
    // Count nested and list-valued conditions once before scoping them per row.
    function cost(value) {
        if (!value || typeof value !== "object") return 1;
        let size = 1;
        for (const key of Object.keys(value)) size += cost(value[key]);
        return size;
    }
    const weight = cost(source.conditions ?? source.state_filter);
    return Math.max(1, Math.min(limit, Math.floor(8192 / weight)));
}

function conditionEntities(conditions, extra) {
    const ids = new Map();
    if (extra) for (const entityId of extra) ids.set(entityId, {entityId, attribute: ""});
    collectConditions(conditions, ids);
    return Array.from(ids.values());
}

function collectConditions(conditions, ids) {
    function add(id, attribute) {
        if (entityReference(id) && (attribute || !ids.has(id)))
            ids.set(id, {entityId: id, attribute: attribute || ""});
    }
    function collect(condition) {
        if (!condition) return;
        const type = condition.condition ?? "state";
        if (["and", "or", "not"].includes(type)) {
            list(condition.conditions).forEach(collect);
            return;
        }
        if (!["state", "numeric_state", "legacy"].includes(type)) return;
        for (const id of subjects(condition)) add(id, condition.attribute);
        if (type === "numeric_state") {
            add(condition.above);
            add(condition.below);
        } else if (type === "state") {
            for (const value of list(condition.state)) add(value);
            for (const value of list(condition.state_not)) add(value);
        }
    }
    array(conditions).forEach(collect);
}

function resolved(value, states) {
    if (!entityReference(value)) return value;
    const row = states.get(value);
    return !row || row.state_present === false || row.available === false || ["unknown", "unavailable"].includes(row.state)
        ? null : row.state;
}

function numeric(value) {
    return (typeof value === "number" || (typeof value === "string" && value.trim()))
        && Number.isFinite(Number(value));
}

function screenMatch(query, width, height) {
    if (typeof query !== "string") return null;
    let matched = true;
    for (const clause of query.split(/\s+and\s+/i)) {
        const match = /^\s*\(\s*(min|max)-(width|height)\s*:\s*(\d+)px\s*\)\s*$/i.exec(clause);
        if (!match) return null;
        const pixels = match[2].toLowerCase() === "width" ? width : height;
        matched = matched && (match[1].toLowerCase() === "min" ? pixels >= +match[3] : pixels <= +match[3]);
    }
    return matched;
}

// A missing state, unrecognised condition or unavailable HA user identity is
// indeterminate. It must not become a positive match by negation.
function testCondition(condition, states, width, height) {
    if (!condition || typeof condition !== "object" || condition instanceof Array) return null;
    const type = condition.condition === undefined ? "state" : condition.condition;
    if (type === "screen") return screenMatch(condition.media_query, width, height);
    if (["and", "or", "not"].includes(type)) {
        const parts = list(condition.conditions);
        if (!parts.length) return null;
        const results = parts.map(part => testCondition(part, states, width, height));
        if (type === "or" && results.includes(true)) return true;
        if (results.includes(null)) return null;
        return type === "not" ? !results.includes(true) : results.every(Boolean);
    }
    if (!["state", "numeric_state", "legacy"].includes(type)
            || condition.for !== undefined || condition.value_template !== undefined
            || (condition.attribute !== undefined && (typeof condition.attribute !== "string" || !condition.attribute))
            || (condition.match !== undefined && condition.match !== "all" &&
                !(type === "state" && condition.match === "any"))) return null;
    const ids = subjects(condition);
    if (!ids.length || !ids.every(entityReference)) return null;
    if (ids.length === 1) return compareReading(condition, type, states.get(ids[0]), states);
    const results = ids.map(id => compareReading(condition, type, states.get(id), states));
    if (condition.match === "any" && results.includes(true)) return true;
    if (results.includes(null)) return null;
    return results.every(Boolean);
}

function compareReading(condition, type, row, states) {
    if (!row || row.state_present === false) return null;
    const value = condition.attribute ? row.attributes?.[condition.attribute] : row.state;
    if (value == null || !["number", "string", "boolean"].includes(typeof value)) return null;
    if (type === "legacy") {
        const expected = condition.value;
        if (expected == null) return null;
        if (condition.operator === "==") return String(value) === String(expected);
        if (condition.operator === "!=") return String(value) !== String(expected);
        if (["in", "not in"].includes(condition.operator) && expected instanceof Array)
            return expected.some(item => String(item) === String(value)) === (condition.operator === "in");
        if (!numeric(value) || !numeric(expected)) return null;
        switch (condition.operator) {
        case ">": return +value > +expected;
        case ">=": return +value >= +expected;
        case "<": return +value < +expected;
        case "<=": return +value <= +expected;
        default: return null;
        }
    }
    if (type === "numeric_state") {
        if (!numeric(value)) return null;
        if (condition.above === undefined && condition.below === undefined) return null;
        const above = resolved(condition.above, states);
        const below = resolved(condition.below, states);
        if ((condition.above !== undefined && !numeric(above)) ||
            (condition.below !== undefined && !numeric(below))) return null;
        return (above === undefined || Number(value) > Number(above)) &&
               (below === undefined || Number(value) < Number(below));
    }
    const negate = condition.state_not !== undefined;
    if (negate === (condition.state !== undefined)) return null;
    const options = list(negate ? condition.state_not : condition.state);
    if (!options.length || options.some(item => item == null || typeof item === "object")) return null;
    const expected = options.map(item => resolved(item, states));
    if (expected.some(item => item != null && typeof item !== "object" && String(item) === String(value)))
        return !negate;
    return expected.some(item => item == null || typeof item === "object") ? null : negate;
}

