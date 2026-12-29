.pragma library
.import "../widgets/homeassistant/Bindings.js" as Bindings

function text(value) {
    return typeof value === "string" || typeof value === "number" ? String(value) : ""
}

function list(value) {
    return value instanceof Array ? Array.from(value) : value == null ? [] : [value]
}

function entityId(value) {
    return typeof value === "string" && /^[a-z0-9_]+\.[a-z0-9_]+$/.test(value) ? value : ""
}

function entity(card) {
    const first = list(card.entities)[0]
    const primary = card.type === "picture-glance" ? card.camera_image : card.entity
    if (primary != null) return entityId(primary)
    if (["history-graph", "statistics-graph", "calendar"].includes(card.type))
        return entityId(first?.entity ?? first)
    return entityId(card.camera_image)
}

// A picture's caption and gestures can belong to a different entity.
function pictureEntity(card, id) {
    const source = entityId(card.camera_image ?? id)
    return /^(camera|image)\./.test(source) ? source : ""
}

// Return a height multiplier. HA picture cards accept a single ratio or a
// percentage of width. Advanced Camera Card also uses a slash separator.
function pictureProportion(card) {
    const raw = text(card.aspect_ratio)
    if (!raw || raw.length > 40) return 0
    const value = raw.trim()
    const ratio = /^(\d{1,5}(?:\.\d{1,6})?)(?:\s*([:x/])\s*(\d{1,5}(?:\.\d{1,6})?)|(%))?$/i.exec(value)
    if (!ratio || +ratio[1] <= 0) return 0
    if (card._whatCameraStatic === true && ratio[2] !== ":" && ratio[2] !== "/") return 0
    const scale = ratio[4] ? +ratio[1] / 100 : +(ratio[3] ?? 1) / +ratio[1]
    return scale >= 0.125 && scale <= 4 ? scale : 0
}

function kind(card) {
    switch (card.type) {
    case "heading": case "section": return "heading"
    case "divider": return "divider"
    case "markdown": return "markdown"
    case "button": case "shortcut": return "button"
    case "entity": case "entity-filter-row": case "attribute": case "entity-badge":
    case "badge": case "tile": case "sensor": case "gauge":
    case "history-graph": case "statistics-graph":
    case "light": case "thermostat": case "humidifier": case "media-control":
    case "alarm-panel": case "weather-forecast": case "calendar": case "todo-list":
    case "picture-entity": case "picture-glance": case "picture":
        return "entity"
    default: return "unsupported"
    }
}

// Only constant, application-owned QML files may be loaded from an imported dashboard.
function body(card, id) {
    if (!id || kind(card) !== "entity") return ""
    switch (card.type) {
    case "gauge": return "readings/GaugeTile.qml"
    case "history-graph": case "statistics-graph": return "details/HistoryTile.qml"
    case "sensor": return ["line","bar"].includes(card.graph) ? "details/HistoryTile.qml" : ""
    case "weather-forecast": return card.show_forecast === false ? "" : "details/ForecastTile.qml"
    case "calendar": return "details/CalendarTile.qml"
    case "todo-list": return "auto"
    case "picture": case "picture-entity": case "picture-glance":
        return pictureEntity(card, id) ? "details/CameraTile.qml" : ""
    case "light": case "thermostat": case "humidifier": case "alarm-panel": case "media-control":
        return "auto"
    case "tile": return list(card.features).length ? "auto" : ""
    default: return ""
    }
}

function bodyHeight(mode, domain) {
    switch (mode) {
    case "readings/GaugeTile.qml": return 100
    case "details/HistoryTile.qml": return 146
    case "details/CameraTile.qml": return 194
    case "details/ForecastTile.qml": return 225
    case "details/CalendarTile.qml": return 184
    case "auto":
        switch (domain) {
        case "light": return 118
        case "input_boolean": case "switch": case "button": case "input_button": case "scene": return 90
        case "fan": case "cover": case "media_player": return 172
        case "climate": case "weather": case "alarm_control_panel": case "todo": return 230
        default: return 136
        }
    }
    return 0
}

function title(card, row, id) {
    if (card.show_name === false) return ""
    if (kind(card) === "heading") return text(card.heading || card.label || card.title)
    return text(card.name) || text(card.title) || text(row.name) || id
}

function state(card, row) {
    const parts = list(card.attribute || card.state_content || "state")
    return parts.map(key => {
        if (typeof key !== "string") return ""
        if (key === "name" && !card.attribute) return text(card.name) || text(row.name) || text(row.entity_id)
        const reading = key === "state" ? row.state : Bindings.actionValue(row.attributes, key)
        if (reading == null || typeof reading === "object") return "—"
        const unit = card.unit ?? (key === "state" ? row.unit : "")
        const value = Bindings.readable(reading, card.precision ?? card.decimals, row)
        return value + (unit ? " " + text(unit) : "")
    }).filter(Boolean).join(" · ")
}

function ink(card, row, fallback) {
    const palette = {red:"#f36b66", pink:"#ed6996", purple:"#ba90ec", "deep-purple":"#9575cd",
        indigo:"#8995ef", blue:"#64b5f6", "light-blue":"#4fc3f7", cyan:"#4dd0e1",
        teal:"#4db6ac", green:"#66bb6a", "light-green":"#9ccc65", lime:"#d4e157",
        yellow:"#ffeb3b", amber:"#ffc107", orange:"#ffa726", "deep-orange":"#ff7043",
        brown:"#bcaaa4", grey:"#bdbdbd", "blue-grey":"#90a4ae", white:"#ffffff", black:"#000000"}
    let color = card.color
    if (card.type === "gauge" && card.severity) {
        let highest = -Infinity
        for (const key of ["green", "yellow", "red"]) {
            const level = card.severity[key]
            if (Number.isFinite(level) && Number(row.state) >= level && level >= highest) {
                highest = level
                color = key
            }
        }
    }
    if (typeof color === "string" && /^#[a-f0-9]{6}$/i.test(color)) return color
    return Bindings.actionValue(palette, color) || fallback
}

function toggleService(entity) {
    const domain = entity.split(".")[0]
    if (domain === "button" || domain === "input_button") return domain + ".press"
    if (domain === "scene") return "scene.turn_on"
    return domain + ".toggle"
}

// Reject target lists, areas, devices and ambiguous targets. Never reinterpret a
// malformed service call as a toggle or an implicit action on the displayed PC.
function command(config, displayed, row) {
    const kind = config?.action
    if (kind === "toggle") {
        if (!displayed || config.target !== undefined || config.data !== undefined
                || config.service_data !== undefined || (config.entity !== undefined && config.entity !== displayed)) return null
        return {entity: displayed, service: toggleService(displayed), data: {}}
    }
    if (kind !== "perform-action" && kind !== "call-service") return null
    let service = entityId(kind === "perform-action" ? config.perform_action : config.service)
    const target = config.target ?? {}
    const values = config.data ?? config.service_data ?? {}
    if (!service || typeof target !== "object" || typeof values !== "object"
            || target instanceof Array || values instanceof Array
            || Object.keys(target).some(key => key !== "entity_id")
            || (config.data != null && config.service_data != null)) return null
    const explicit = Object.prototype.hasOwnProperty.call(target, "entity_id")
    if (explicit && Object.prototype.hasOwnProperty.call(values, "entity_id")) return null
    const targets = list(explicit ? target.entity_id : values.entity_id)
    const namedScript = service.startsWith("script.") && !["script.turn_on", "script.turn_off", "script.toggle", "script.reload"].includes(service)
    const id = targets.length === 1 ? entityId(targets[0])
        : namedScript && !explicit && !Object.prototype.hasOwnProperty.call(values, "entity_id") ? service : ""
    if (!id || (namedScript && id !== service)) return null
    const domain = id.split(".")[0]
    if (["homeassistant.toggle", "homeassistant.turn_on", "homeassistant.turn_off"].includes(service))
        service = domain + "." + service.split(".")[1]
    if (!service.startsWith(domain + ".")) return null
    const data = Bindings.actionData(values)
    delete data.entity_id
    // A script button with no variables uses this exact script's Run grant.
    // Never turn an arbitrary service or a supplied set of inputs into a run.
    if (service === "script.turn_on" && !["script.turn_on", "script.turn_off", "script.toggle", "script.reload"].includes(id)
            && Object.keys(values).every(key => key === "entity_id"))
        service = id
    if (service === "light.turn_on" && Number.isInteger(data.brightness) && data.brightness >= 0 && data.brightness <= 255
            && data.brightness_pct === undefined && !(row?.entity_id === id
                && row.actions?.some(action => action.id === service && action.fields?.some(field => field.name === "brightness")))) {
        // Zero means off. Rounding the dimmest on setting to zero flips the action.
        data.brightness_pct = data.brightness === 0 ? 0 : Math.max(1, Math.round(data.brightness * 100 / 255))
        delete data.brightness
    }
    if (service === "light.turn_on" && Object.keys(data).length === 1 && data.effect !== undefined) service = "light.set_effect"
    if (service === "climate.set_temperature" && (data.target_temp_low !== undefined || data.target_temp_high !== undefined))
        service = "climate.set_temperature_range"
    return {entity:id, service, data}
}

function grantFor(row, request) {
    if (!request || row.entity_id !== request.entity) return null
    const values = request.data
    if (Bindings.actionConflict(request.service, values)) return null
    return (row.actions || []).find(grant => grant.id === request.service && Object.keys(values).every(key => {
        const field = (grant.fields || []).find(item => item.name === key)
        return field && !Bindings.secret(field) && Bindings.validActionValue(field, values[key], grant.id)
    })) || null
}
