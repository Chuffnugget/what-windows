.pragma library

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
    return attrs[field];
}
function attributeValue(row, binding) {
    return binding.attribute ? (row.attributes || {})[binding.attribute] : row.state;
}
function readable(value) {
    return value === undefined || value === null || typeof value === "object" ? "—" : String(value);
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
