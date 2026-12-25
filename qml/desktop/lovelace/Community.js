.pragma library

// Compatibility is data-only. Never resolve a module, script, resource or
// component URL from an imported type. Keep the original map for YAML edits.
function list(value) { return value instanceof Array ? Array.from(value) : []; }
function literal(value) {
    return typeof value === "string" && !/\[\[\[|{{|{%/.test(value) ? value : "";
}
function id(value) {
    return typeof value === "string" && /^[a-z0-9_]+\.[a-z0-9_]+$/.test(value) ? value : "";
}
function layout(type) {
    switch (type) {
    case "custom:horizontal-layout": return "horizontal-layout";
    case "custom:vertical-layout": return "vertical-layout";
    case "custom:grid-layout": return "grid-layout";
    case "custom:masonry-layout": return "masonry";
    default: return "";
    }
}

function series(items) {
    const result = [];
    for (const entry of list(items)) {
        const entity = id(typeof entry === "string" ? entry : entry?.entity);
        if (entity) {
            const row = {entity, name: literal(entry?.name || entry?.label)};
            const digits = entry?.precision ?? entry?.decimals ?? entry?.float_precision;
            if (Number.isInteger(digits) && digits >= 0 && digits <= 6) row.precision = digits;
            result.push(row);
        }
    }
    return result;
}

// The same restricted WHAT integration that renders widget expressions
// checks every helper and every referenced entity against this PC's grants.
// Inline a common pair of chip aliases without evaluating any JavaScript.
function displayTemplate(value) {
    if (typeof value !== "string" || value.length > 1024 || value.includes("[[[") || !/\{[{%]/.test(value)) return "";
    const aliases = /^\s*\{%\s*set s = states\(['"]([a-z0-9_]+\.[a-z0-9_]+)['"]\)\s*%\}\s*\{%\s*set u = state_attr\(['"]([a-z0-9_]+\.[a-z0-9_]+)['"]\s*,\s*['"]unit_of_measurement['"]\) or ['"]([a-zA-Z°% ]{0,10})['"]\s*%\}\s*/.exec(value);
    if (aliases) {
        value = value.slice(aliases[0].length)
            .replace(/\(s\|float/g,"(states('" + aliases[1] + "')|float")
            .replace(/\{\{\s*u\s*\}\}/g,"{{ state_attr('" + aliases[2] + "','unit_of_measurement') or '" + aliases[3] + "' }}");
    }
    // Compile only a literal state lookup, preserving non-numeric state
    // handling and every dependency. Keep the original YAML untouched.
    value = value.replace(/\bis_number\(\s*states\(\s*(['"])([a-z0-9_]+\.[a-z0-9_]+)\1\s*\)\s*\)/g,
                          "what_is_number('$2')");
    return value.length <= 1024 ? value : "";
}

function captionFields(card) {
    return list(card?._whatTemplates).slice(0,3).filter(field => field &&
        ["primary","secondary","icon"].includes(field.name) &&
        typeof field.source === "string" && field.source.length > 0 &&
        field.source.length <= 1024 && !field.source.includes("[[["));
}

function templateCard(c) {
    const primary = String(c.primary || c.content || c.name || "");
    const secondary = String(c.secondary || "");
    const re = /\b(?:states|state_attr|is_state|has_value)\(\s*['"]([a-z0-9_]+\.[a-z0-9_]+)['"]/;
    const first = re.exec((primary + "\n" + secondary).slice(0,4096))?.[1];
    const entity = id(c.entity) || first;
    const fields = [];
    for (const [name, value] of [["primary",primary],["secondary",secondary],["icon",c.icon]]) {
        const source = displayTemplate(value);
        if (source) fields.push({name,source});
    }
    return Object.assign({}, c, {type: entity ? "entity" : "button", entity, name: literal(primary),
        icon: literal(c.icon), show_state: !!entity, _whatCompact: true,
        _whatTemplates: fields, _whatSecondary: literal(secondary),
        tap_action: c.tap_action || {action: entity ? "more-info" : "none"}});
}

// These fields only affect the face. An imported state override can never
// change the linked entity, grants, actions, routes or a delegate's URL.
function styleColour(value, theme, fallback) {
    if (typeof value !== "string" || value.length > 96) return fallback;
    const s = value.trim().toLowerCase();
    if (/^#(?:[0-9a-f]{3}|[0-9a-f]{6})$/.test(s)) return s;
    const variable = /^var\(--([a-z-]+)(?:,\s*(#[0-9a-f]{6}))?\)$/.exec(s);
    if (variable) {
        switch (variable[1]) {
        case "primary-color": case "accent-color": case "state-icon-active-color": return theme.accent;
        case "primary-text-color": return theme.ink;
        case "secondary-text-color": case "disabled-text-color": return theme.muted;
        case "secondary-background-color": return theme.alternateRow || fallback;
        case "ha-card-background": case "card-background-color": return theme.surface || fallback;
        case "warning-color": return theme.warning;
        case "error-color": return theme.error;
        default: return variable[2] || fallback;
        }
    }
    if (["transparent","white","grey","gray","red","yellow","orange","blue","green","purple","cyan","black","pink","teal"].includes(s)) return s;
    const rgb = /^rgba?\(\s*(\d{1,3})\s*,\s*(\d{1,3})\s*,\s*(\d{1,3})(?:\s*,\s*(0?\.\d{1,3}|0|1))?\s*\)$/.exec(s);
    if (!rgb || +rgb[1] > 255 || +rgb[2] > 255 || +rgb[3] > 255) return fallback;
    return Qt.rgba(+rgb[1]/255, +rgb[2]/255, +rgb[3]/255, rgb[4] === undefined ? 1 : +rgb[4]);
}

function buttonFace(card, row, theme) {
    const match = list(card.state).slice(0,64).find(rule => {
        if (!rule || typeof rule !== "object") return false;
        const op = rule.operator || "==";
        if (op === "default") return true;
        if (row.state == null || rule.value == null || row.available === false) return false;
        const a = String(row.state), b = String(rule.value);
        if (op === "==" || op === "=") return a === b;
        if (op === "!=") return a !== b;
        if (!a.trim() || !b.trim() || !Number.isFinite(+a) || !Number.isFinite(+b)) return false;
        return (op === ">" && +a > +b) || (op === "<" && +a < +b) ||
               (op === ">=" && +a >= +b) || (op === "<=" && +a <= +b);
    });
    function style(group, key) {
        for (const set of [match?.styles, card.styles])
            for (const item of list(set?.[group]).slice(0,48))
                if (item && item[key] !== undefined) return item[key];
        return undefined;
    }
    const border = style("card","border");
    const edge = typeof border === "string" && border.length <= 110 ? border.replace(/^\d+px\s+solid\s+/,"") : "";
    const size = (value, min, max) => typeof value === "string" && /^\d{1,3}px$/.test(value)
        ? Math.max(min, Math.min(max, parseInt(value))) : 0;
    const icon = literal(match?.icon);
    const text = styleColour(style("card","color"),theme,null);
    // Match a small set of named grid areas. Never pass dashboard CSS to Qt.
    const areas = literal(style("grid","grid-template-areas")).trim().replace(/\s+/g," ");
    const horizontal = ['"i n"', '"i n s"', '"i n" "i s"', '"i n s" "i l s"'].includes(areas);
    const iconWidth = size(style("icon","width"),14,86);
    const iconBox = size(style("img_cell","width"),16,90);
    return {
        icon: /^mdi:[a-z0-9-]+$/.test(icon) ? icon : "",
        title: literal(match?.name),
        label: card.show_label ? literal(match?.label || card.label) : "",
        ink: styleColour(style("icon","color") ?? match?.color ?? card.color,theme,null),
        nameInk: styleColour(style("name","color"),theme,text),
        valueInk: styleColour(style("state","color"),theme,text),
        background: styleColour(style("card","background") ?? style("card","background-color"),theme,null),
        border: styleColour(edge,theme,null),
        horizontal,
        trailing: areas === '"i n s"' || areas === '"i n s" "i l s"',
        minHeight: size(style("card","height"),36,180),
        iconBox: Math.max(iconBox,iconWidth),
        iconFill: styleColour(style("img_cell","background"),theme,null),
        iconSize: iconWidth,
        radius: size(style("card","border-radius"),0,38),
        nameSize: size(style("name","font-size"),10,26),
        stateSize: size(style("state","font-size"),10,38)
    };
}

// Recognise two common formats as data. A script is never executed.
function buttonDisplay(card, row) {
    const source = card.state_display;
    if (typeof source !== "string" || source.length > 1024) return "";
    const percent = /Number\(\s*entity\.attributes\?*\.(current_humidity|humidity)\s*\)/.exec(source);
    if (percent && source.includes("Math.round") && source.includes("%")) {
        const value = row.attributes?.[percent[1]];
        return value != null && String(value).trim() && Number.isFinite(Number(value)) ? Math.round(+value) + "%" : "—";
    }
    if (source.includes("entity.attributes?.mode") && source.includes(".toUpperCase()"))
        return String(row.attributes?.mode ?? row.attributes?.preset_mode ?? row.attributes?.action ?? row.state ?? "—").toUpperCase();
    return literal(source);
}

// The native renderer cannot evaluate frontend identities, template inheritance,
// lock timers or JS predicates. Never substitute a default toggle for one.
function protectedButton(c) {
    if (!c || !(c._whatButton === true || c.type === "custom:button-card" || c.type === "custom:button-text-card"))
        return false;
    const guarded = item => item != null && item !== false && item.enabled !== false;
    return c.template !== undefined || guarded(c.lock) || guarded(c.protect)
        || ["press_action", "release_action", "icon_press_action", "icon_release_action"]
            .some(key => c[key] !== undefined)
        || ["tap_action", "hold_action", "double_tap_action", "icon_tap_action",
            "icon_hold_action", "icon_double_tap_action"].some(key => guarded(c[key]?.protect));
}

function buttons(c) {
    const main = Object.assign({}, c, {type: "button", name: literal(c.name), icon: literal(c.icon),
        label: literal(c.label), _whatButton: true});
    const extras = [];
    const fields = c.custom_fields || {};
    // Some button-card grids are solely containers for other buttons.
    // Respect an exact one-row ordering without inserting a blank outer tile.
    if (!c.entity && !c.name && !c.icon && !c.tap_action && !c.hold_action && !c.double_tap_action &&
            !c.icon_tap_action && !c.icon_hold_action && !c.icon_double_tap_action) {
        const layout = list(c.styles?.grid).find(item => item?.["grid-template-areas"]);
        const areas = literal(layout?.["grid-template-areas"]).trim();
        if (areas.length <= 512 && /^"[\w-]+(?:\s+[\w-]+)+"$/.test(areas)) {
            const names = areas.slice(1,-1).split(/\s+/);
            if (names.length <= 8 && names.length === Object.keys(fields).length &&
                    new Set(names).size === names.length && names.every(name =>
                        Object.prototype.hasOwnProperty.call(fields, name) && fields[name]?.card?.type))
                return {type:"horizontal-stack", cards:names.map(name => fields[name].card), _whatDerived:true};
        }
    }
    for (const value of Object.values(fields))
        if (value?.card?.type) extras.push(value.card);
    return extras.length ? {type: "vertical-stack", cards: [main].concat(extras), _whatDerived: true} : main;
}

function entitiesCard(c, type, entries) {
    const rows = series(entries).map(row => Object.assign({}, row, {type}));
    if (!rows.length) return c;
    return {type: "vertical-stack", title: literal(c.title || c.name),
        cards: rows.map(row => Object.assign({}, c, {entities: undefined, title: undefined,
            visibility: undefined}, row)), _whatDerived: true};
}

function chip(c) {
    if (c?.type === "template") return templateCard(c);
    if (c?.type === "conditional") return Object.assign({}, c, {card: chip(c.chip)});
    if (!c || typeof c !== "object") return {type: "unsupported-chip"};
    const entity = id(c.entity);
    return Object.assign({}, c, {type: c.type === "weather" ? "weather-forecast" : entity ? "entity" : "button",
        name: literal(c.name || c.content), _whatCompact: true, show_forecast: false});
}

function fixedContainer(c) {
    return c?.type === "custom:auto-entities" && ((c.card?.cards instanceof Array && c.card.cards.length > 0)
        || (c.card?.type === "custom:tabbed-card" && c.card.tabs instanceof Array && c.card.tabs.length > 0));
}

// These filters control visibility of a fixed stack without changing its
// children. Only literal entity IDs can use ordinary shared-entity watches.
function fixedMatches(c) {
    if (!fixedContainer(c) || c.show_empty !== false || c.else || c.filter?.template
            || list(c.entities).length || (c.card_param && c.card_param !== "entities")) return null;
    const include = list(c.filter?.include);
    const exclude = list(c.filter?.exclude);
    if (!(c.filter?.include instanceof Array)
            || (c.filter.exclude != null && !(c.filter.exclude instanceof Array))
            || !include.concat(exclude).every(rule => id(rule?.entity_id) && rule.entity_id.length <= 255
            && Object.keys(rule).every(key => key === "entity_id" || key === "options"))) return null;
    const excluded = new Set(exclude.map(rule => rule.entity_id));
    return Array.from(new Set(include.map(rule => rule.entity_id).filter(key => !excluded.has(key))));
}

function adapt(c) {
    const type = c?.type;
    if (typeof type !== "string" || !type.startsWith("custom:")) return c;
    const map = (kind, fields) => Object.assign({}, c, {type: kind}, fields || {});
    const entity = id(c.entity);
    const native = layout(type);
    if (native) return map(native);
    switch (type.slice(7)) {
    case "layout-card": return map(layout(c.layout_type) || "horizontal-layout");
    case "state-switch":
        // User, browser and hash conditions are local to the HA frontend.
        return entity && c.states && typeof c.states === "object" && !(c.states instanceof Array)
            ? map("state-choice") : c;
    case "digital-clock": return map("desktop-clock");
    case "banner-card": {
        const heading = list(c.heading).filter(item => typeof item === "string" && !item.startsWith("mdi:")).join(" ");
        const name = literal(heading || c.heading || c.title);
        const entries = series(c.entities);
        return entries.length ? {type:"glance",title:name,entities:entries} : {type:"heading",heading:name};
    }
    case "air-visual-card": {
        const air = id(c.air_quality_index) || entity;
        return air ? map("gauge", {entity:air, min:0, max:c.max || 500}) : c;
    }
    case "device-card": {
        const device = c.device_id || c.device;
        if (typeof device === "string" && /^[a-f0-9]{32}$/.test(device))
            return {type:"community-entities",device,title:literal(c.title || c.name)};
        return entity ? map("entity") : series(c.entities).length
            ? map("entities",{entities:series(c.entities)}) : c;
    }
    case "stack-in-card": return map(c.mode === "horizontal" ? "horizontal-stack" : "vertical-stack");
    case "horizontal-stack-in-card": case "paper-buttons-row":
        return list(c.buttons).length ? map("horizontal-stack", {cards: list(c.buttons).map(chip), _whatDerived: true}) : map("horizontal-stack");
    case "vertical-stack-in-card": return map("vertical-stack");
    case "expander-card": return map("expandable");
    case "tabbed-card": return map("tabs");
    case "swipe-card": case "simple-swipe-card": return map("slides");
    case "config-template-card": return c.card?.type ? map("vertical-stack", {cards: [c.card], _whatDerived: true}) : c;
    case "auto-entities": {
        // Fixed child cards must survive even if there are no dynamic rows.
        // Pass the original child through the regular card adapter, including
        // its own visibility, swipe or tab handling. It has no editable path.
        if (fixedContainer(c)) return {type:"vertical-stack", cards:[c.card], _whatDerived:true};
        const include = list(c.filter?.include);
        const rows = series(c.entities);
        if (!rows.length && !c.filter?.exclude && !c.filter?.template && include.length === 1
                && include[0] && Object.keys(include[0]).length === 1
                && ["entities","glance"].includes(c.card?.type)
                && typeof include[0].domain === "string" && /^[a-z][a-z0-9_]{0,63}$/.test(include[0].domain))
            return {type: "community-entities", domain: include[0].domain, title: literal(c.card.title)};
        if (c.filter?.exclude || c.filter?.template || include.some(rule => !id(rule?.entity_id)
                || Object.keys(rule).some(key => !["entity_id", "options"].includes(key)))) return c;
        for (const rule of include) rows.push({entity: rule.entity_id});
        return rows.length ? {type: "entities", entities: rows, title: literal(c.card?.title)} : c;
    }
    case "mushroom-chips-card":
        return map("horizontal-stack", {cards: list(c.chips).map(chip), _whatDerived: true});
    case "mushroom-title-card": return map("heading", {heading: literal(c.title || c.subtitle)});
    case "mushroom-template-card": case "mushroom-legacy-template-card": case "template-entity-row":
    case "mushroom-template-badge": return templateCard(c);
    case "button-card": case "button-text-card": return buttons(c);
    case "bubble-card":
        if (c.card_type === "separator") return map("heading", {heading: literal(c.name)});
        if (c.card_type === "pop-up") return c;
        if (c.card_type === "media-player") return map("media-control");
        if (c.card_type === "climate") return map("thermostat");
        return entity ? map("tile", {features: [{}]}) : buttons(c);
    case "mini-graph-card": case "apexcharts-card": case "plotly-graph":
    case "what-sensor-graph-card": case "uptime-card": {
        const rows = series(c.series || c.slots || c.entities || [entity]);
        return rows.length ? map("history-graph", {entity: undefined, entities: rows,
            title: literal(c.title || c.header?.title || c.name)}) : c;
    }
    case "mini-media-player": case "mushroom-media-player-card": return map("media-control");
    case "volcano-hybrid-card": {
        const linked = series(c.stop_all_entities);
        if (entity) linked.unshift({entity});
        if (!linked.length && typeof c.device === "string" && /^[a-f0-9]{32}$/.test(c.device))
            return {type: "community-entities", device: c.device, title: literal(c.name) || "Volcano Hybrid"};
        if (!linked.length) return map("heading", {heading: "Volcano Hybrid · Select linked entities in YAML"});
        return {type: "entities", title: literal(c.name) || "Volcano Hybrid", entities: linked};
    }
    case "mushroom-light-card": case "light-entity-card": case "hue-like-light-card":
    case "rgb-light-card": return map("light");
    case "better-thermostat-normal-climate-card": case "mushroom-climate-card":
    case "mini-climate-card": case "simple-thermostat": return map("thermostat");
    case "mushroom-alarm-control-panel-card": return map("alarm-panel");
    case "mushroom-humidifier-card": return map("humidifier");
    case "circle-sensor-card": case "modern-circular-gauge": case "gauge-card-pro":
    case "extended-gauge": case "bar-card":
        return entity ? map("gauge") : entitiesCard(c, "gauge", c.entities);
    case "blind-card": case "vertical-slider-cover-card":
        return entity ? map("tile", {features: [{}]}) : entitiesCard(Object.assign({}, c, {features: [{}]}), "tile", c.entities);
    case "mushroom-number-card": case "mushroom-select-card": case "mushroom-cover-card":
    case "mushroom-fan-card": case "mushroom-vacuum-card": case "mushroom-lock-card":
    case "mushroom-update-card": case "slider-entity-row": case "purifier-card":
        return map("tile", {features: [{}]});
    case "mushroom-entity-card": case "mushroom-person-card": case "mushroom-entity-badge":
    case "secondaryinfo-entity-row": case "badge-card":
        return map("entity");
    case "what-display-layout-card":
        return map("entity", {_whatDisplays:true});
    case "multiple-entity-row": case "fold-entity-row": {
        const head = c.head || entity;
        const entries = series([head].concat(list(c.entities)));
        if (type === "custom:fold-entity-row")
            return {type:"expandable", expanded:c.open === true, _whatDerived:true,
                title:literal(c.head?.name || c.head?.label || c.name) || entries[0]?.entity || "",
                cards:[{type:"entities", entities:entries}]};
        return map("entities", {entities: entries});
    }
    case "battery-state-card": case "timer-bar-card": case "logbook-card":
        return entity ? map("entity") : map("entities", {entities: series(c.entities)});
    case "calendar-card-pro": case "atomic-calendar-revive":
        return map("calendar", {entities: series(c.entities)});
    case "weather-card": case "simple-weather-card": case "clock-weather-card":
    case "hourly-weather": return map("weather-forecast");
    case "advanced-camera-card": case "frigate-card": case "surveillance-card": {
        const cameras = list(c.cameras).map(cam => cam?.camera_entity || cam?.entity || cam);
        // Advanced Camera Card and Frigate use view.default for initial playback.
        // Keep their live default while honoring an explicit non-live view.
        const playback = c.camera_view ?? ((c.view?.default ?? "live") === "live" ? "live" : "auto");
        return entitiesCard(Object.assign({}, c, {camera_view: playback}), "picture-entity", cameras);
    }
    default: return c;
    }
}
