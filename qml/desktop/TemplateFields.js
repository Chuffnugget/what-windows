.pragma library

function expression(value) {
    return typeof value === "string" && /\{[{%#]/.test(value);
}

// Existing profiles have no title flag. Default to literal for every linked
// file, including legacy widgets whose subtype changed after linking.
function literalTitle(kind, settings) {
    return settings?.documentRef !== undefined
        && (kind !== "Document" || settings.documentTitleTemplate !== true);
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
