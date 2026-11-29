.pragma library

function expression(value) {
    return typeof value === "string" && /\{[{%#]/.test(value);
}

function fields(kind) {
    const keys = ["name", "icon", "iconColor", "visible"];
    if (kind !== "HomeMarker" && kind !== "JumpLink") keys.push("caption");
    if (kind === "HomeMarker") keys.push("label");
    if (["HaGauge", "HaValue", "HaEntity", "HaSlider", "HaNumber"].includes(kind))
        keys.push("decimals");
    if (kind === "HaGauge") keys.push("gaugeMin", "gaugeMax", "warningThreshold");
    return keys;
}

function home(settings, fallback) {
    for (const ref of [settings.templateHome, settings.display, settings.action]) {
        if (ref && (ref.installationId || ref.sourceSlot || ref.entityId))
            return ref.installationId || "";
    }
    return fallback || "";
}

function convert(key, raw) {
    const text = String(raw).trim();
    if (key === "visible") {
        if (/^(true|on|1|yes)$/i.test(text)) return true;
        if (/^(false|off|0|no)$/i.test(text)) return false;
        return undefined;
    }
    if (["gaugeMin", "gaugeMax", "decimals", "warningThreshold"].includes(key)) {
        const n = Number(text);
        if (!text || !Number.isFinite(n) || (key === "decimals" && (!Number.isInteger(n) || n < 0 || n > 6)))
            return undefined;
        return n;
    }
    if (key === "iconColor" && !/^#[0-9a-f]{6}$/i.test(text)) return undefined;
    if (key === "icon" && !/^(mdi:)?[a-z0-9]+(?:-[a-z0-9]+)*$/.test(text)) return undefined;
    return String(raw);
}

function validActionResult(spec, raw) {
    if (raw === undefined) return false;
    const value = String(raw).trim();
    switch (spec.type) {
    case "number": {
        const n = Number(value);
        return value !== "" && Number.isFinite(n) && n >= (spec.min ?? -1e15) && n <= (spec.max ?? 1e15);
    }
    case "boolean": return /^(true|false)$/i.test(value);
    case "select": return (spec.options || []).includes(String(raw));
    case "color":
        try {
            const rgb = JSON.parse(value);
            return Array.isArray(rgb) && rgb.length === 3 && rgb.every(n => Number.isInteger(n) && n >= 0 && n <= 255);
        } catch (err) { return false; }
    default: return String(raw).length >= (spec.min_length || 0) && String(raw).length <= (spec.max_length ?? 1024);
    }
}
