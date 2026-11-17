.pragma library

function snap(value, step) {
    return step > 0 ? Math.round(value / step) * step : value;
}

function intersects(a, b, gap) {
    return a.x < b.posX + b.w + gap && a.x + a.w + gap > b.posX
        && a.y < b.posY + b.h + gap && a.y + a.h + gap > b.posY;
}

function openPosition(widgets, viewport, width, height, step) {
    const gap = 24;
    const columns = Math.max(1, Math.floor((viewport.width + gap) / (width + gap)));
    for (let row = 0; row <= widgets.length + 1; ++row) {
        for (let col = 0; col < columns; ++col) {
            const candidate = {x: snap(viewport.x + col * (width + gap), step),
                               y: snap(viewport.y + row * (height + gap), step), w: width, h: height};
            let free = true;
            for (let i = 0; i < widgets.length; ++i) {
                if (intersects(candidate, widgets[i], 16)) { free = false; break; }
            }
            if (free) return {x: candidate.x, y: candidate.y};
        }
    }
    // Tall or unusually large existing cards may occupy every scanned slot.
    // Fall back below all occupied space, including the snap rounding margin.
    let bottom = viewport.y;
    for (let i = 0; i < widgets.length; ++i)
        bottom = Math.max(bottom, widgets[i].posY + widgets[i].h);
    return {x: snap(viewport.x, step), y: snap(bottom + gap + step / 2, step)};
}

function tidy(widgets, viewport, step) {
    const gap = step > 0 ? Math.ceil(24 / step) * step : 24;
    const originX = snap(viewport.x, step);
    let x = originX, y = snap(viewport.y, step), rowHeight = 0;
    const result = [];
    for (let i = 0; i < widgets.length; ++i) {
        const item = widgets[i];
        const width = item.kind === "JumpLink" ? item.w : item.kind === "HomeMarker" ? 220 : item.w >= 400 ? 480 : 320;
        const height = (item.kind === "JumpLink" || item.kind === "HomeMarker") ? 44 : Math.max(200, item.h);
        if (x > originX && x + width > originX + viewport.width) {
            x = originX;
            y += rowHeight + gap;
            rowHeight = 0;
        }
        result.push({idKey: item.idKey, posX: x, posY: y, w: width, h: height});
        x += width + gap;
        rowHeight = Math.max(rowHeight, height);
    }
    return result;
}

function bounds(widgets) {
    if (!widgets.length) return null;
    let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity;
    for (let i = 0; i < widgets.length; ++i) {
        const item = widgets[i];
        left = Math.min(left, item.posX); top = Math.min(top, item.posY);
        right = Math.max(right, item.posX + item.w); bottom = Math.max(bottom, item.posY + item.h);
    }
    return {x: left, y: top, width: right - left, height: bottom - top};
}
