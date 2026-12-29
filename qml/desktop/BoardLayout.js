.pragma library

const coordinateLimit = 10000000;

function worldCoordinate(value) {
    return Math.max(-coordinateLimit, Math.min(coordinateLimit, value));
}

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
        const spanX = (columns - 1) * dx, spanY = (Math.ceil(count / columns) - 1) * dy;
        const w = width + spanX, h = height + spanY;
        const tail = count % columns;
        // Bound the last viewer's origin before searching. Clamping individual
        // viewers after placement would stack them at a coordinate limit.
        const shape = {w, h, maxX: coordinateLimit - spanX, maxY: coordinateLimit - spanY,
            tailWidth: tail ? width + (tail - 1) * dx : w, fullHeight: tail ? h - dy : h};
        const at = findBlockOrigin(widgets, viewport, point, shape, step, gap, visibleOnly);
        return at && {x: at.x, y: at.y, width: w, height: h, columns, dx, dy};
    }
    const preferred = Math.min(count, across);
    if (count <= across * rows) {
        // Try the usual row first, then wrap a batch into a narrower free space.
        // Two batches of equal height can leave different openings in the last row.
        const minimum = Math.ceil(count / rows);
        for (let columns = preferred; columns >= minimum; --columns) {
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

function findBlockOrigin(widgets, viewport, point, shape, step, gap, visibleOnly) {
    const up = v => step > 0 ? Math.ceil(v / step) * step : v;
    const down = v => step > 0 ? Math.floor(v / step) * step : v;
    const right = viewport.x + viewport.width - shape.w, bottom = viewport.y + viewport.height - shape.h;
    const minX = up(visibleOnly ? Math.max(-coordinateLimit, viewport.x) : -coordinateLimit);
    const minY = up(visibleOnly ? Math.max(-coordinateLimit, viewport.y) : -coordinateLimit);
    const maxX = down(visibleOnly ? Math.min(shape.maxX, right) : shape.maxX);
    const maxY = down(visibleOnly ? Math.min(shape.maxY, bottom) : shape.maxY);
    if (minX > maxX || minY > maxY) return null;
    function origin(value, low, high, min, max) {
        const preferred = Math.max(up(low), Math.min(down(high), snap(value, step)));
        return Math.max(min, Math.min(max, preferred));
    }
    const x = origin(point.x, viewport.x, right, minX, maxX);
    const y = origin(point.y, viewport.y, bottom, minY, maxY);
    // An obstacle to the right of the last viewer in a partial row only
    // needs to clear the complete rows above it.
    function depth(left, item) {
        if (left >= item.posX + item.w + gap || left + shape.w + gap <= item.posX) return 0;
        return left + shape.tailWidth + gap > item.posX ? shape.h : shape.fullHeight;
    }
    if (!widgets.some(item => {
        const h = depth(x, item);
        return h && y < item.posY + item.h + gap && y + h + gap > item.posY;
    })) return {x, y};

    let best = null, distance = Infinity;
    function choose(left, top) {
        const cost = Math.abs(left - x) + Math.abs(top - y);
        if (cost >= distance) return;
        best = {x: left, y: top};
        distance = cost;
    }
    // Scan once per obstacle edge, independent of grid density. The lower
    // ends of the forbidden intervals stay ordered even when depth changes.
    const screen = {x: viewport.x, y: viewport.y, w: viewport.width, h: viewport.height};
    const obstacles = visibleOnly ? widgets.filter(item => intersects(screen, item, gap)) : widgets.slice();
    obstacles.sort((a, b) => (b.posY + b.h) - (a.posY + a.h));
    const edges = new Set([x]);
    for (const item of obstacles) {
        edges.add(down(item.posX - gap - shape.w));
        if (shape.tailWidth < shape.w) edges.add(down(item.posX - gap - shape.tailWidth));
        edges.add(up(item.posX + item.w + gap));
    }
    for (const left of edges) {
        if (left < minX || left > maxX || Math.abs(left - x) >= distance) continue;
        let top = maxY;
        for (const item of obstacles) {
            const h = depth(left, item);
            if (!h) continue;
            const start = up(item.posY + item.h + gap);
            if (start <= top) choose(left, Math.max(start, Math.min(top, y)));
            top = Math.min(top, down(item.posY - gap - h));
            if (top < minY) break;
        }
        if (top >= minY) choose(left, Math.min(top, y));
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
