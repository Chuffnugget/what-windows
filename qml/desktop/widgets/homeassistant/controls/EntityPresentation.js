.pragma library
.import "../Bindings.js" as Bindings

function actionIcon(id) {
    const name = (id || "").split(".").pop()
    const icons = {media_play:"play", media_pause:"pause", media_stop:"stop", media_play_pause:"play-pause",
        media_previous_track:"skip-previous", media_next_track:"skip-next", turn_on:"power", turn_off:"power",
        open_cover:"chevron-up", close_cover:"chevron-down", stop_cover:"stop", lock:"lock", unlock:"lock-open-variant",
        return_to_base:"home-outline", alarm_disarm:"shield-off-outline", cancel:"close", start:"play", pause:"pause"}
    return Object.prototype.hasOwnProperty.call(icons, name) ? "mdi:" + icons[name] : ""
}

function entryState(tile, shortFormat, longFormat) {
    if (!tile?.hasReading) return "—"
    if (tile.sourceBinding?.attribute) return tile.valueText
    const value = String(tile.value ?? tile.valueText)
    const kind = tile.definition?.kind
    if (kind === "HaTime" && /^\d{2}:\d{2}(:\d{2})?$/.test(value)) {
        const parts = value.split(":").map(Number)
        return Qt.formatTime(new Date(2000, 0, 1, parts[0], parts[1], parts[2] || 0), Qt.locale().timeFormat(shortFormat))
    }
    if (["HaDate","HaDateTime"].includes(kind)) {
        const parts = /^(\d{4})-(\d{2})-(\d{2})(?:[ T](\d{2}):(\d{2})(?::(\d{2}))?)?$/.exec(value)
        if (parts) {
            const date = new Date(+parts[1], +parts[2]-1, +parts[3], +(parts[4] || 0), +(parts[5] || 0), +(parts[6] || 0))
            return kind === "HaDate" ? Qt.formatDate(date, Qt.locale().dateFormat(longFormat))
                                    : Qt.formatDateTime(date, Qt.locale().dateTimeFormat(shortFormat))
        }
    }
    return tile.valueText
}

function key(action) {
return JSON.stringify([action.id, Array.from(action.fields || [], field => field.name)])
}

function fieldValue(row, name) {
    const attrs = row.attributes || {}
    if (row.domain === "input_datetime") {
        const [date, time] = String(row.state || "").split(" ")
        if (name === "datetime") return attrs.has_date && attrs.has_time ? row.state : undefined
        if (name === "date") return attrs.has_date ? date : undefined
        if (name === "time") return attrs.has_date ? time : date
    }
    switch (name) {
    case "position": return attrs.current_position ?? attrs.position
    case "tilt_position": return attrs.current_tilt_position
    case "seek_position": return attrs.media_position
    case "activity": return attrs.current_activity
    case "operation_mode": return attrs.operation_mode ?? row.state
    case "humidity": return attrs.humidity
    case "away_mode": return attrs.away_mode === "on" ? true : attrs.away_mode === "off" ? false : attrs.away_mode
    default: return Bindings.controlValue(row, name)
    }
}

function validNumber(value) {
    return (typeof value === "number" || (typeof value === "string" && value.trim() !== ""))
        && Number.isFinite(Number(value))
}

function displayNumber(row, name, value) {
    if (!validNumber(value)) return "—"
    let number = Number(value)
    let unit = ""
    if (name === "volume_level") {
        number = Math.round(number * 100)
        unit = "%"
    } else if (name === "seek_position") {
        return Math.floor(number / 60) + ":" + String(Math.floor(number % 60)).padStart(2, "0")
    } else if (["percentage", "position", "tilt_position", "humidity"].includes(name)) {
        unit = "%"
    } else if (["temperature", "target_temp_low", "target_temp_high"].includes(name)) {
        unit = row.attributes?.temperature_unit || row.unit || "°"
    } else if (name === "value") {
        unit = row.unit || ""
    }
    // Keep fine steps visible for other adjustable inputs.
    const label = unit === "%" || unit.startsWith("°") || unit === "K"
        ? Bindings.readable(number) : String(Number(number.toFixed(4)))
    return label + (unit && unit !== "%" && !unit.startsWith("°") ? " " : "") + unit
}

function hasDeviceFace(domain) {
    return ["climate","water_heater","media_player","cover","fan","vacuum","timer","lock","alarm_control_panel"].includes(domain)
}

function typeFor(action, row) {
    const fields = Array.from(action.fields || [])
    if (action.confirm || !fields.length || action.id.startsWith("script.")) return "button"
    if (action.id === "climate.set_temperature_range" && fields.length === 2
        && fields[0].name === "target_temp_low" && fields[1].name === "target_temp_high") return "range"
    if (action.id === "input_datetime.set_datetime" && fields.length === 2
        && fields[0].type === "date" && fields[1].type === "time") return "entry"
    if (fields.length !== 1 || !fields[0].required) return "button"
    const field = fields[0]
    if (Bindings.secret(field)) return "button"
    if (field.type === "number" && row.attributes?.mode !== "box" && validNumber(field.min)
        && validNumber(field.max) && field.max > field.min) return "slider"
    if (field.type === "select" || field.type === "boolean") return field.type
    if (["text", "date", "time", "datetime", "number"].includes(field.type)) return "entry"
    return "button"
}

function primaryButton(row, action) {
    if (row.domain === "media_player") {
        const primary = ["media_previous_track", row.state === "playing" ? "media_pause" : "media_play", "media_next_track"]
        if (row.state === "off") primary.unshift("turn_on")
        return primary.includes(action.id.split(".")[1])
    }
    if (row.domain === "cover") return !action.id.includes("tilt")
    return true
}

function humanState(state) {
    const words = String(state || "").replace(/_/g, " ")
    return words.charAt(0).toUpperCase() + words.slice(1)
}

function binaryState(row) {
    const attrs = row.attributes || {}
    const on = row.state === "on";
    switch (attrs.device_class) {
    case "door": case "garage_door": case "opening": case "window": return on ? qsTr("Open") : qsTr("Closed");
    case "lock": return on ? qsTr("Unlocked") : qsTr("Locked");
    case "motion": return on ? qsTr("Motion detected") : qsTr("Clear");
    case "occupancy": case "presence": return on ? qsTr("Occupied") : qsTr("Clear");
    case "connectivity": return on ? qsTr("Connected") : qsTr("Disconnected");
    case "plug": return on ? qsTr("Plugged in") : qsTr("Unplugged");
    case "battery": return on ? qsTr("Low") : qsTr("Normal");
    case "battery_charging": return on ? qsTr("Charging") : qsTr("Not charging");
    case "moisture": return on ? qsTr("Wet") : qsTr("Dry");
    case "problem": return on ? qsTr("Problem") : qsTr("OK");
    case "safety": return on ? qsTr("Unsafe") : qsTr("Safe");
    case "power": return on ? qsTr("Power detected") : qsTr("No power");
    case "light": return on ? qsTr("Light detected") : qsTr("No light");
    case "cold": return on ? qsTr("Cold") : qsTr("Normal");
    case "heat": return on ? qsTr("Hot") : qsTr("Normal");
    case "running": return on ? qsTr("Running") : qsTr("Stopped");
    case "moving": return on ? qsTr("Moving") : qsTr("Stopped");
    case "update": return on ? qsTr("Update available") : qsTr("Up to date");
    case "smoke": case "gas": case "carbon_monoxide": case "tamper": case "vibration":
    case "sound":
        return on ? qsTr("Detected") : qsTr("Clear");
    default: return on ? qsTr("On") : qsTr("Off");
    }
}

function stateLabel(row, original) {
    if (row.domain === "binary_sensor" && (row.state === "on" || row.state === "off") && original === row.state)
        return binaryState(row)
    if (row.unit || ["text", "input_text", "select", "input_select", "sensor", "input_number", "number"].includes(row.domain))
        return original
    const states = {off:qsTr("Off"), on:qsTr("On"), heat_cool:qsTr("Heat / cool"), heat:qsTr("Heat"), cool:qsTr("Cool"),
        auto:qsTr("Auto"), dry:qsTr("Dry"), fan_only:qsTr("Fan"), idle:qsTr("Idle"), locked:qsTr("Locked"),
        unlocked:qsTr("Unlocked"), playing:qsTr("Playing"), paused:qsTr("Paused"), closed:qsTr("Closed"), open:qsTr("Open")}
    if (Object.prototype.hasOwnProperty.call(states, row.state)) return states[row.state]
    if (["vacuum","alarm_control_panel","timer","cover","lock","climate","fan","media_player"].includes(row.domain) && original === row.state)
        return humanState(original)
    return original
}

// A card can narrow these choices. Grants are always checked independently
// against the current entity and action before the control can run.
function cardControls(row, card, choices) {
    if (!card) return choices
    if (row.domain === "climate") {
        const collapse = card.collapsible_controls && row.state === "off"
        return choices.filter(action => {
            if (["climate.set_temperature", "climate.set_temperature_range"].includes(action.id))
                return !collapse && card.show_temperature_control !== false
            if (action.id === "climate.turn_off") return !card.disable_off
            return !collapse || ["climate.turn_on", "climate.set_hvac_mode"].includes(action.id)
        })
    }
    if (row.domain !== "media_player") return choices
    const hide = card.hide || {}
    const steps = card.volume_stateless === true && choices.some(a => a.id === "media_player.volume_up")
    return choices.filter(action => {
        switch (action.id) {
        case "media_player.turn_on": case "media_player.turn_off": return !hide.power
        case "media_player.volume_set": return !hide.volume && !steps
        case "media_player.volume_up": case "media_player.volume_down": return !hide.volume
        case "media_player.volume_mute": return !hide.mute
        case "media_player.select_source": return !hide.source && card.source !== false
        case "media_player.select_sound_mode": return !hide.sound_mode && card.sound_mode !== false
        case "media_player.media_seek": return !hide.progress
        case "media_player.media_previous_track": return !hide.controls && !hide.prev
        case "media_player.media_next_track": return !hide.controls && !hide.next
        case "media_player.media_play": case "media_player.media_pause": return !hide.controls && !hide.play_pause
        case "media_player.media_stop": return !hide.controls && !hide.stop
        case "media_player.shuffle_set": return !hide.shuffle
        case "media_player.repeat_set": return !hide.repeat
        default: return true
        }
    })
}

function controls(row, capabilities, actions) {
    const list = Array.from(capabilities || [])
    const domain = row.domain
    // A switch has one power button. Prefer an explicitly granted on/off action
    // for the current state, with toggle as a fallback on integrations that use it.
    if (["on", "off"].includes(row.state) && list.some(action => action.id === domain + ".toggle")) {
        const powerIds = ["turn_on", "turn_off", "toggle"].map(service => domain + "." + service)
        const desired = domain + (row.state === "on" ? ".turn_off" : ".turn_on")
        const granted = Array.from(actions || [])
        const choice = [desired, domain + ".toggle"].find(id => granted.some(action => action.id === id))
            || (list.some(action => action.id === desired) ? desired : domain + ".toggle")
        return list.filter(action => !powerIds.includes(action.id) || action.id === choice)
    }
    return list
}
