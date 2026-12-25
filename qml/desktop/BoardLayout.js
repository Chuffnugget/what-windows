.pragma library

function snap(value, step) {
    return step > 0 ? Math.round(value / step) * step : value;
}

function intersects(a, b, gap) {
    return a.x < b.posX + b.w + gap && a.x + a.w + gap > b.posX
        && a.y < b.posY + b.h + gap && a.y + a.h + gap > b.posY;
}

// Place a single widget or a batch of documents around the pointer. Keep
// the visible bounds independent of the preferred origin.
function placeBlock(widgets, viewport, point, width, height, count, step) {
    const gap = 16;
    const up = v => step > 0 ? Math.ceil(v / step) * step : v;
    const dx = up(width + gap), dy = up(height + gap);
    const across = Math.max(1, 1 + Math.floor((viewport.width - width) / dx));
    const rows = Math.max(1, 1 + Math.floor((viewport.height - height) / dy));
    function arrange(columns, visibleOnly) {
        const w = width + (columns - 1) * dx;
        const h = height + (Math.ceil(count / columns) - 1) * dy;
        const at = findBlockOrigin(widgets, viewport, point, w, h, step, gap, visibleOnly);
        return at && {x: at.x, y: at.y, width: w, height: h, columns, dx, dy};
    }
    const preferred = Math.min(count, across);
    if (count <= across * rows) {
        // Try the usual row first, then wrap a batch into a narrower free space.
        // For each remaining height only the narrowest shape needs checking.
        const minimum = Math.ceil(count / rows);
        for (let columns = preferred; columns >= minimum; --columns) {
            if (columns !== preferred && columns > minimum
                    && Math.ceil(count / columns) === Math.ceil(count / (columns - 1))) continue;
            const fit = arrange(columns, true);
            if (fit) return fit;
        }
        return arrange(preferred, false);
    } else {
        // Match the screen aspect ratio before zooming out for a larger batch.
        const ideal = Math.sqrt(count * dy * viewport.width / (dx * viewport.height));
        return arrange(Math.max(1, Math.min(count, Math.round(ideal))), false);
    }
}

function findBlockOrigin(widgets, viewport, point, w, h, step, gap, visibleOnly) {
    const up = v => step > 0 ? Math.ceil(v / step) * step : v;
    const down = v => step > 0 ? Math.floor(v / step) * step : v;
    function origin(value, low, high) {
        return Math.max(up(low), Math.min(down(high), snap(value, step)));
    }
    const right = viewport.x + viewport.width - w, bottom = viewport.y + viewport.height - h;
    const x = origin(point.x, viewport.x, right);
    const y = origin(point.y, viewport.y, bottom);
    if (visibleOnly && (x > right || y > bottom)) return null;
    let best = null, distance = Infinity;
    function choose(left, top) {
        const cost = Math.abs(left - x) + Math.abs(top - y);
        if (cost >= distance) return;
        best = {x: left, y: top};
        distance = cost;
    }
    function consider(left, top) {
        if (Math.abs(left - x) + Math.abs(top - y) >= distance) return;
        const block = {x: left, y: top, w, h};
        if (!widgets.some(widget => intersects(block, widget, gap))) choose(left, top);
    }
    consider(x, y);
    if (!best && visibleOnly) {
        // A gap can require movement on both axes. At each possible column
        // edge, scan the occupied vertical intervals once and keep the closest gap.
        // This is bounded by the widget count, independent of the grid size.
        const screen = {x: viewport.x, y: viewport.y, w: viewport.width, h: viewport.height};
        const visible = widgets.filter(item => intersects(screen, item, gap)).sort((a, b) => a.posY - b.posY);
        const edges = new Set([x]);
        for (const item of visible) {
            edges.add(down(item.posX - gap - w));
            edges.add(up(item.posX + item.w + gap));
        }
        for (const left of edges) {
            if (left < viewport.x || left > right || Math.abs(left - x) >= distance) continue;
            let top = up(viewport.y);
            for (const item of visible) {
                if (left >= item.posX + item.w + gap || left + w + gap <= item.posX) continue;
                const end = down(item.posY - gap - h);
                if (top <= end) choose(left, Math.min(end, Math.max(top, y)));
                top = Math.max(top, up(item.posY + item.h + gap));
                if (top > bottom) break;
            }
            if (top <= bottom) choose(left, Math.max(top, y));
        }
    }
    if (!best && !visibleOnly) {
        for (const item of widgets) {
            consider(down(item.posX - gap - w), y);
            consider(up(item.posX + item.w + gap), y);
            consider(x, down(item.posY - gap - h));
            consider(x, up(item.posY + item.h + gap));
        }
    }
    return best;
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
        const width = item.w;
        const height = item.h;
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
