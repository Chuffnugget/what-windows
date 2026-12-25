.pragma library

function homeLabel(bridge, binding) {
    return bridge?.installations.find(site => site.id === binding.installationId)?.displayName
        || binding.installationName || binding.sourceName || "";
}

function saved(installation, row) {
    return { installationId: installation.id, installationName: installation.name,
             entityId: row.entity_id, registryId: row.registry_id || "", entityName: row.name || row.entity_id };
}
const domainIcons = {
    action: "mdi:gesture-tap",
    ai_task: "mdi:star-four-points",
    air_quality: "mdi:air-filter",
    alarm_control_panel: "mdi:shield",
    alert: "mdi:alert-circle",
    assist_satellite: "mdi:account-voice",
    automation: "mdi:robot",
    binary_sensor: "mdi:radiobox-blank",
    button: "mdi:button-pointer",
    calendar: "mdi:calendar",
    camera: "mdi:video",
    climate: "mdi:thermostat",
    conversation: "mdi:forum-outline",
    counter: "mdi:counter",
    cover: "mdi:window-open",
    date: "mdi:calendar",
    datetime: "mdi:calendar-clock",
    device_tracker: "mdi:account",
    event: "mdi:eye-check",
    fan: "mdi:fan",
    geo_location: "mdi:map-marker",
    group: "mdi:group",
    humidifier: "mdi:air-humidifier",
    image: "mdi:image",
    image_processing: "mdi:image-search",
    infrared: "mdi:led-on",
    input_boolean: "mdi:check-circle-outline",
    input_button: "mdi:gesture-tap-button",
    input_datetime: "mdi:calendar-clock",
    input_number: "mdi:ray-vertex",
    input_select: "mdi:format-list-bulleted",
    input_text: "mdi:form-textbox",
    lawn_mower: "mdi:robot-mower",
    light: "mdi:lightbulb",
    lock: "mdi:lock",
    media_player: "mdi:cast",
    notify: "mdi:message",
    number: "mdi:ray-vertex",
    persistent_notification: "mdi:bell",
    person: "mdi:account",
    proximity: "mdi:map-marker-distance",
    radio_frequency: "mdi:radio-tower",
    remote: "mdi:remote",
    scene: "mdi:palette",
    schedule: "mdi:calendar-week",
    script: "mdi:script-text",
    select: "mdi:format-list-bulleted",
    sensor: "mdi:eye",
    siren: "mdi:bullhorn",
    stt: "mdi:microphone-message",
    sun: "mdi:white-balance-sunny",
    switch: "mdi:toggle-switch-variant",
    text: "mdi:form-textbox",
    time: "mdi:clock",
    timer: "mdi:timer-outline",
    todo: "mdi:clipboard-list",
    tts: "mdi:speaker-message",
    update: "mdi:package-up",
    vacuum: "mdi:robot-vacuum",
    valve: "mdi:valve-open",
    wake_word: "mdi:chat-sleep",
    water_heater: "mdi:water-boiler",
    weather: "mdi:weather-partly-cloudy",
    zone: "mdi:map-marker-radius"
};
function entityIcon(row) {
    if (row.icon) return row.icon;
    return Object.prototype.hasOwnProperty.call(domainIcons, row.domain) ? domainIcons[row.domain] : "mdi:shape-outline";
}
function automaticDisplay(installation, row) {
    return Object.assign(saved(installation, row), {icon: entityIcon(row)});
}
function wire(binding) {
    return {entity_id: binding.entityId || "", registry_id: binding.registryId || ""};
}
function variant(descriptor) {
    return (descriptor.fields || []).map(field => field.name).join(",");
}
function matchesAction(descriptor, binding) {
    return descriptor.id === binding.service && (!binding.variant || variant(descriptor) === binding.variant);
}
// Keep ISO values saved through YAML valid even when the editor suggests a
// more specific format. Use UTC so local daylight saving cannot change a date.
function validDate(value) {
    const date = value.match(/^(\d{4})(-?)(\d{2})\2(\d{2})$/);
    const parsed = new Date(0);
    if (date) {
        parsed.setUTCFullYear(Number(date[1]), Number(date[3]) - 1, Number(date[4]));
        return date[1] !== "0000" && parsed.getUTCMonth() === Number(date[3]) - 1
            && parsed.getUTCDate() === Number(date[4]);
    }
    const week = value.match(/^(\d{4})(-?)W(\d{2})(?:\2([1-7]))?$/);
    if (!week || week[1] === "0000" || week[3] === "00") return false;
    // Week one contains January 4. A week's Thursday determines its ISO year.
    const year = Number(week[1]);
    parsed.setUTCFullYear(year, 0, 4);
    const thursday = 8 - (parsed.getUTCDay() || 7) + 7 * (Number(week[3]) - 1);
    parsed.setUTCDate(thursday);
    if (parsed.getUTCFullYear() !== year) return false;
    parsed.setUTCDate(parsed.getUTCDate() + Number(week[4] || 1) - 4);
    return parsed.getUTCFullYear() <= 9999;
}
// Use the same field contract for live controls, saved defaults and templates.
// A selector's step is an editor hint, not a service validation rule.
function validActionValue(field, value, service) {
    switch (field.type) {
    case "select": return (field.options || []).includes(value);
    case "boolean": return typeof value === "boolean";
    case "number": return Number.isFinite(value) && value >= (field.min ?? -1e15) && value <= (field.max ?? 1e15);
    // A QVariantList restored from a profile is a QML sequence. It inherits
    // Array methods but does not pass Array.isArray() in Qt 6.11.
    case "color": return value instanceof Array && value.length === 3
        && value.every(channel => Number.isInteger(channel) && channel >= 0 && channel <= 255);
    }
    if (typeof value !== "string") return false;
    // Qt 6.11's Array.from(string) counts both halves of a surrogate pair.
    // HA validates the number of Unicode code points.
    const length = value.replace(/[\uD800-\uDBFF][\uDC00-\uDFFF]/g, ".").length;
    if (length < (field.min_length ?? 0) || length > (field.max_length ?? 1024)) return false;
    if (field.type === "text") return !field.required || length > 0 || !service
        || (field.name === "value" && !secret(field) && ["text.set_value", "input_text.set_value"].includes(service));
    // The clock and offset may independently use compact or colon-separated
    // notation. Each must keep its own separator when seconds are present.
    const time = /^(?:[01]\d|2[0-3])(?:(:?)[0-5]\d(?:\1[0-5]\d)?)?(?:[.,]\d+)?(?:Z|[+-](?:[01]\d|2[0-3])(?:(:?)[0-5]\d(?:\2[0-5]\d(?:[.,]\d+)?)?)?)?$/;
    if (field.type === "time") return time.test(value.replace(/^T/, ""));
    if (field.type === "date") return validDate(value);
    if (field.type !== "datetime") return false;
    const parts = value.split(/[ Tt]/);
    return validDate(parts[0]) && (parts.length === 1 || (parts.length === 2 && time.test(parts[1])));
}
// Home Assistant checks these constraints after rendering action templates.
// Both light keys are present even if templated. Compare temperatures only
// when both numbers are known, never the expression strings themselves.
function actionConflict(service, data) {
    if (service === "light.turn_on" && data.rgb_color !== undefined && data.color_temp_kelvin !== undefined)
        return qsTr("Choose either a colour or a colour temperature.");
    if (service === "climate.set_temperature_range" && Number.isFinite(data.target_temp_low)
            && Number.isFinite(data.target_temp_high) && data.target_temp_low > data.target_temp_high)
        return qsTr("The low temperature must be at or below the high temperature.");
    return "";
}
// Match desktop_templates.action_values before checking the typed value.
// Number accepts hex, and JSON.parse loses the distinction between integer
// and floating-point RGB channels. Neither is valid in these HA fields.
function actionResult(spec, raw) {
    if (typeof raw !== "string") return undefined;
    let value = raw;
    if (spec.type === "number") {
        const decimal = raw.trim();
        if (!/^[+-]?(?:\d(?:_?\d)*(?:\.(?:\d(?:_?\d)*)?)?|\.\d(?:_?\d)*)(?:[eE][+-]?\d(?:_?\d)*)?$/.test(decimal)) return undefined;
        value = Number(decimal.replace(/_/g, ""));
    } else if (spec.type === "boolean") {
        if (!/^(true|false)$/i.test(raw)) return undefined;
        value = raw.toLowerCase() === "true";
    } else if (spec.type === "color") {
        if (/[.eE]/.test(raw)) return undefined;
        try { value = JSON.parse(raw); } catch (err) { return undefined; }
    }
    return validActionValue(spec, value) ? value : undefined;
}
function validActionResult(spec, raw) {
    return actionResult(spec, raw) !== undefined;
}
// Script argument names such as "constructor" are legal in Home Assistant.
// Never interpret an inherited member as a supplied value.
function actionValue(data, name) {
    return data && Object.prototype.hasOwnProperty.call(data, name) ? data[name] : undefined;
}
function actionData(values) {
    return Object.assign(Object.create(null), values || {});
}
function actionInput(name, value) {
    const data = actionData();
    data[name] = value;
    return data;
}
function actionDefaults(action, binding, isTemplate) {
    if (typeof binding.variant === "string" && variant(action) !== binding.variant) return {};
    const data = actionData();
    for (const field of action.fields || []) {
        const value = actionValue(binding.data, field.name);
        if (!secret(field) && value !== undefined && (isTemplate(value) || validActionValue(field, value, action.id)))
            data[field.name] = value;
    }
    return data;
}
function fieldChanged(action, binding, filter) {
    if (!binding.field || !filter) return false;
    const fields = (action.fields || []).filter(field => field.name === binding.field);
    return !actionField(filter, {fields});
}
function revisedAction(row, binding, isTemplate, definition) {
    if (!binding.service) return null;
    const action = row.actions?.find(candidate => matchesAction(candidate, binding));
    if (!action || (typeof binding.variant === "string" && variant(action) !== binding.variant)) {
        // Only a named script has a unique run action across changed variants.
        // Never retarget a saved button to a different service or capability.
        return definition.kind === "HaButton" && binding.service.startsWith("script.") && binding.service === row.entity_id
            ? row.actions?.find(candidate => candidate.id === binding.service) || null : null;
    }
    if (fieldChanged(action, binding, definition.filter)) return action;
    return Object.keys(actionDefaults(action, binding, isTemplate)).length !== Object.keys(binding.data || {}).length ? action : null;
}
function key(binding) {
    return JSON.stringify([binding.installationId || "", binding.registryId || "", binding.entityId || ""]);
}
function legacyLight(settings) {
    const display = settings.display || {};
    const action = settings.action || {};
    if (display.attribute || (display.entityId && !display.entityId.startsWith("light."))) return true;
    if (action.service || action.variant || action.field || Object.keys(action.data || {}).length) return true;
    if (action.reviewRequired && !display.reviewRequired) return true;
    if (!action.entityId && !action.registryId) return false;
    if (!display.entityId && !display.registryId) return true;
    if ((action.installationId || action.sourceSlot) !== (display.installationId || display.sourceSlot)) return true;
    return action.registryId && display.registryId ? action.registryId !== display.registryId
                                                   : action.entityId !== display.entityId;
}
function actionField(filter, descriptor) {
    const types = ({slider: ["number"], selector: ["select"], text: ["text"], date: ["date"],
                    time: ["time"], datetime: ["datetime"]})[filter] || [];
    return (descriptor.fields || []).find(field => types.includes(field.type) && !secret(field));
}
function actionsFor(definition, row) {
    const list = row.actions || [];
    if (definition.filter === "toggle")
        return list.filter(action => action.id.endsWith(".toggle") || action.id.endsWith(".turn_on") || action.id.endsWith(".turn_off"));
    if (["slider","selector","text","date","time","datetime"].includes(definition.filter))
        return list.filter(action => !!actionField(definition.filter, action));
    return list;
}
function compatible(entry, row) {
    if (!entry.filter) return false;
    if (entry.kind === "HaEntity") return true;
    const filter = entry.filter;
    if (["button","toggle","slider","selector","text","date","time","datetime"].includes(filter))
        return actionsFor(entry, row).length > 0;
    if (filter === "graph" || filter === "gauge") {
        const state = row.state;
        const numeric = state !== null && state !== undefined && String(state).trim() !== "" && Number.isFinite(Number(state));
        return numeric || !!row.unit || ["number","input_number","counter"].includes(row.domain)
            || ["measurement","total","total_increasing"].includes((row.attributes || {}).state_class);
    }
    if (entry.kind === "HaAdvanced" && row.domain === "action") return true;
    if (entry.kind === "HaLight") return row.domain === "light";
    if (filter === "presence") return ["person", "device_tracker"].includes(row.domain);
    if (filter === "admin") return row.domain === "action";
    if (filter === "value" || filter === "indicator") return true;
    return row.domain === filter && (!entry.control || (row.actions || []).length > 0);
}
function secret(field) {
    return field.sensitive === true || field.secret === true || /(?:password|passcode|token|secret|(?:^|_)(?:pin|code)(?:$|_))/i.test(field.name);
}
function controlValue(row, field) {
    // Action fields can have different names from the attributes reporting their current values.
    const attrs = row.attributes || {};
    if (row.domain === "cover" && field === "position") return attrs.current_position;
    if (row.domain === "light" && field === "brightness_pct")
        return typeof attrs.brightness === "number" ? attrs.brightness * 100 / 255 : undefined;
    if ((row.domain === "climate" && field === "hvac_mode") || field === "option" || field === "value")
        return row.state;
    return actionValue(attrs, field);
}
function attributeValue(row, binding) {
    return binding.attribute ? (row.attributes || {})[binding.attribute] : row.state;
}
// Local samples bypass the publishing policy. Format only the label, keeping
// the original state for plots, templates, comparisons and control inputs.
function readable(value, digits, row) {
    if (value == null || typeof value === "object") return "—";
    const text = String(value);
    const explicit = Number.isInteger(digits) && digits >= 0 && digits <= 6;
    if (typeof value !== "number" && (typeof value !== "string" || !text.trim())) return text;
    if (!explicit && typeof value === "string") {
        // A text field, option, zero-padded identifier or version is not a measurement.
        if (["input_text", "text", "input_select", "select", "update"].includes(row?.domain)
            || !/^[+-]?(?:(?:0|[1-9]\d*)(?:\.\d+)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(text)) return text;
    }
    const number = Number(value);
    if (!Number.isFinite(number) || Math.abs(number) > Number.MAX_SAFE_INTEGER) return text;
    if (explicit) return number.toLocaleString(Qt.locale(), "f", digits);
    if (Number.isInteger(number)) return String(number);
    const fixed = number.toFixed(2);
    const places = fixed.endsWith(".00") ? 0 : fixed.endsWith("0") ? 1 : 2;
    return (Number(fixed) || 0).toLocaleString(Qt.locale(), "f", places);
}

function requestedLightState(service, data, wasOn) {
    const off = service === "light.turn_off" || (service === "light.toggle" && wasOn) || data.brightness_pct === 0;
    return Object.assign({}, data, {state: off ? "off" : "on"});
}

function lightStateMatches(request, row) {
    if (row.state !== request.state) return false;
    if (request.state === "off") return true;
    const attrs = row.attributes || {};
    if (request.brightness_pct !== undefined && !(typeof attrs.brightness === "number"
            && Math.abs(Math.round(attrs.brightness * 100 / 255) - request.brightness_pct) <= 1)) return false;
    if (request.color_temp_kelvin !== undefined && !(typeof attrs.color_temp_kelvin === "number"
            && Math.abs(attrs.color_temp_kelvin - request.color_temp_kelvin) <= 25)) return false;
    if (request.effect !== undefined && attrs.effect !== request.effect) return false;
    if (request.rgb_color) {
        if (attrs.rgb_color?.length !== 3) return false;
        // HA can report the same hue normalized to full brightness after an HS/XY conversion.
        const scale = rgb => 255 / Math.max(1, ...rgb);
        const lhs = scale(request.rgb_color), rhs = scale(attrs.rgb_color);
        return request.rgb_color.every((channel, i) => Math.abs(channel * lhs - attrs.rgb_color[i] * rhs) <= 6);
    }
    return true;
}
