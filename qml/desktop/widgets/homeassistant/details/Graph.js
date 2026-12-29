.pragma library

// The importer and native History graph use the same data-only vocabulary.
// Nothing in a chart can select a QML file, execute a formatter or change a grant.
function list(v) { return v instanceof Array ? Array.from(v) : []; }
function object(v) { return v && typeof v === "object" && !(v instanceof Array) ? v : {}; }
function number(v, fallback, low, high) {
    const n = typeof v === "string" && v.trim() ? Number(v) : v;
    return Number.isFinite(n) ? Math.max(low, Math.min(high, n)) : fallback;
}
function digits(v) { return Number.isInteger(v) && v >= 0 && v <= 6 ? v : undefined; }
function text(v) {
    return (typeof v === "string" || typeof v === "number") && !/\[\[\[|{{|{%/.test(String(v))
        ? String(v).slice(0, 128) : "";
}
function colour(value, fallback) {
    const names = {red:"#f36b66", blue:"#64b5f6", green:"#66bb6a", yellow:"#efc53c", orange:"#ffa726",
        pink:"#ed6996", purple:"#b287de", teal:"#4db6ac", cyan:"#4dd0e1", indigo:"#8995ef",
        white:"#ffffff", black:"#000000", grey:"#9e9e9e", amber:"#ffca28", "light-blue":"#4fc3f7"};
    const token = text(value).toLowerCase();
    if (/^#[0-9a-f]{6}$/.test(token)) return token;
    if (/^#[0-9a-f]{3}$/.test(token)) return "#" + token[1].repeat(2) + token[2].repeat(2) + token[3].repeat(2);
    const rgb = /^rgb\(\s*(\d{1,3}),\s*(\d{1,3}),\s*(\d{1,3})\s*\)$/.exec(token);
    if (rgb) return "#" + rgb.slice(1).map(n => Math.min(255, Number(n)).toString(16).padStart(2, "0")).join("");
    return Object.prototype.hasOwnProperty.call(names, token) ? names[token] : fallback;
}
function duration(value, fallback) {
    const m = /^(\d+(?:\.\d+)?)\s*(min|m|s|h|d|w)$/.exec(text(value));
    return m ? Number(m[1]) * ({s:1/3600, m:1/60, min:1/60, h:1, d:24, w:168})[m[2]] : fallback;
}
function entityId(value) {
    // Only captions have a 128-character display limit. A shortened entity ID
    // could resolve to a different sensor on the same installation.
    return typeof value === "string" && value.length <= 255 && /^[a-z0-9_]+\.[a-z0-9_]+$/.test(value) ? value : "";
}
function inputs(card, primary) {
    let items = list(card.entities || card.series || card.slots);
    if (!items.length && card.entity) items = [{entity: card.entity}];
    if (primary) items.unshift(Object.assign({}, object(card.primary), {entity: primary}));
    return items.map(raw => typeof raw === "string" ? {entity: raw} : object(raw))
        .filter(r => entityId(r.entity) || Number.isFinite(r.static_value));
}
function configuration(card, primary, accent, decimals) {
    const c = object(card), show = object(c.show);
    const mini = c._whatGraphType === "mini-graph-card";
    const what = c._whatGraphType === "what-sensor-graph-card";
    const native = !!primary || !c.type;
    // The WHAT card uses slot.unit only as a caption. Its sensor and
    // recorder units still determine conversions and axis grouping.
    const slotLabels = what && !native;
    const stats = !native && c.type === "statistics-graph";
    const requested = stats ? number(c.days_to_show, 30, 0.05, 366) * 24
        : duration(c.graph_span, number(c.hours_to_show, native || what ? 1 : 24, 0.05, 8784));
    const period = stats || requested > 24 || (native && c.period && c.period !== "auto") ? (["5minute", "hour", "day", "week", "month", "year"].includes(c.period)
        ? c.period : requested > 48 ? "day" : "hour") : "";
    const hours = number(requested, 1, .05, period ? 8784 : 24);
    const pph = number(c.points_per_hour, mini ? 0.5 : what ? 30 : c.detail === 2 ? 12 : c.detail === 1 ? 1 : 120, .01, 720);
    const buckets = Math.max(2, Math.min(720, Math.round(hours * pph)));
    const rawStats = (typeof c.stat_types === "string" ? [c.stat_types] : list(c.stat_types))
        .filter(k => ["min","max","mean","sum","state","change"].includes(k));
    const statTypes = period ? (rawStats.length ? [...new Set(rawStats)] : stats ? ["mean", "min", "max"] : ["mean"]) : [];
    const items = inputs(c, primary);
    const palette = [accent, "#62b4ff", "#efc53c", "#59c679", "#b486ee", "#ff866e", "#3fd7cd", "#f181b2"];
    const colours = list(c.line_color);
    const rows = items.slice(0, 16).map((raw, i) => {
        const e = Object.assign({}, object(c.all_series_config), raw);
        const type = e.graph ?? e.type ?? show.graph ?? c.chart_type ?? c.graph;
        const bar = ["column","bar","bar-stack","scatter-bar"].includes(type);
        const data = e.show || {};
        const name = text(e.name ?? e.label ?? (i === 0 ? c.name : ""));
        const axis = text(e.y_axis ?? e.yaxis_id ?? e.yaxis);
        const secondary = axis === "secondary" || axis === "y2";
        const scale = object(c.y_axis?.[secondary ? "secondary" : "primary"]);
        const factor = number(e.value_factor ?? scale.value_factor ?? (secondary ? c.value_factor_secondary : c.value_factor),
                              1, -1e12, 1e12);
        const thresholds = list(e.color_thresholds || e.color_threshold || c.color_thresholds)
            .filter(step => Number.isFinite(step?.value) && colour(step.color, ""))
            .slice(0, 32).map(t => ({value:t.value, color:colour(t.color, accent)})).sort((a,b) => a.value - b.value);
        const color = colour(e.color || e.colour || e.line?.color || colours[i % colours.length] || c.line_color || c.color,
                             palette[i % palette.length]);
        const fill = e.show_fill ?? e.fill ?? show.fill ?? (what ? i === 0 : mini || type === "area" || items.length === 1);
        const group = duration(e.group_by?.duration, c.group_by === "hour" ? 1 : c.group_by === "date" ? 24 : 0);
        const line = e.line_style || c.line_style || e.line?.dash;
        const spec = {
            entity: entityId(e.entity), attribute: text(e.attribute || (i === 0 && c.attribute)),
            name, color, thresholds, smoothColors:(e.color_thresholds_transition || c.color_thresholds_transition) !== "hard",
            unit: slotLabels ? "" : text(e.unit || (i === 0 && c.unit)),
            unitLabel: slotLabels ? text(raw.unit).slice(0, 24) : "",
            decimals: digits(e.decimals ?? e.precision ?? e.float_precision
                ?? c.decimals ?? c.precision ?? decimals ?? (what ? 1 : undefined)),
            axis: axis === "y2" ? "secondary" : axis === "y" ? "primary" : axis,
            shared: c.scale === "shared", bar,
            visible: type !== false && e.show_graph !== false && data.in_chart !== false && show.graph !== false && e.visible !== false,
            showState: show.state !== false && (e.show_state ?? data.in_header ?? (what || native || i === 0)),
            stateMode: show.state,
            // A mini-graph indicator and an adaptive text colour are independent.
            // Other chart types retain their automatic multi-reading colours.
            stateColor: typeof e.state_adaptive_color === "boolean" ? e.state_adaptive_color
                : mini ? false : what ? true : undefined,
            showIndicator: e.show_indicator === true, legendValue: e.show_legend_state === true,
            legend: (show.legend ?? c.show_legend ?? c.showlegend ?? c.show_names ?? (!c.hide_legend && items.length > 1)) !== false
                && e.show_legend !== false && data.in_legend !== false && e.showlegend !== false,
            stroke: e.show_line !== false && e.mode !== "markers",
            width: number(e.line_width ?? e.stroke_width ?? e.line?.width ?? c.line_width, mini ? 5 : what ? 3 : 2, .5, 14),
            fill: fill === false || fill === "none" ? false : fill === "fade" ? "fade" : true,
            points: (e.show_points ?? show.points) === true || text(e.mode).includes("markers"),
            dashed: ["dashed","dash","dot","dotted"].includes(line), dots: ["dot","dotted"].includes(line),
            smooth: e.smoothing ?? c.smoothing ?? (e.curve === "smooth" || mini),
            stepped: e.curve === "stepline" || ["hv","vh","hvh","vhv"].includes(e.line?.shape),
            aggregate: text(e.aggregate_func || e.group_by?.func || c.aggregate_func || "avg"),
            buckets: group > 0 ? Math.max(2, Math.min(720, Math.round(hours / group))) : buckets,
            fixed: Number.isFinite(e.static_value) ? e.static_value : null,
            fixedValue: e.fixed_value === true, baseline: number(e.baseline ?? c.baseline, 0, -1e15, 1e15),
            factor,
            log: !!(e.logarithmic ?? c.logarithmic ?? c.logarithmic_scale),
            map: list(e.state_map || scale.state_map || c.state_map).slice(0, 128)
        };
        // Auto has no axis until the unit arrives. Keep the alternate settings
        // immutable so switching units cannot contaminate a later rendering.
        if (!axis && !spec.shared) {
            const right = object(c.y_axis?.secondary);
            const rightFactor = number(e.value_factor ?? right.value_factor ?? c.value_factor_secondary, 1, -1e12, 1e12);
            const rightMap = !e.state_map && (right.state_map || scale.state_map)
                ? list(right.state_map || c.state_map).slice(0, 128) : spec.map;
            if (rightFactor !== factor || rightMap !== spec.map)
                spec.secondary = Object.assign({}, spec, {factor:rightFactor, map:rightMap});
        }
        return spec;
    });
    return {rows, show, card:c, hours, period, statTypes, buckets, requested:items.length,
        interval: Math.round(number(c.update_interval, 1, 1, 3600) * 1000),
        // A one-second live update must never run a database query every second.
        refresh: Math.round(number(c.history_interval ?? c.refresh_interval, period ? 300 : 60, 15, 3600) * 1000),
        showLabels: show.labels ?? (mini ? "hover" : true),
        showRight: show.labels_secondary ?? (mini ? "hover" : true),
        graph: rows.some(r => r.visible), hideUnit: show.info_hide_unit === true,
        showStats: !!(show.average || show.extrema),
        barSpace: number(c.bar_spacing, 2, 0, 24),
        fontScale: number(c.font_size, 100, 50, 180) / 100};
}
function query(config, row) {
    const result = {hours:config.hours, sample_limit:Math.min(720, Math.max(120, config.period ? 720 : 4 * row.buckets))};
    if (row.attribute) result.attribute = row.attribute;
    if (config.period) {
        result.period = config.period;
        result.stat_types = config.statTypes;
    } else if (row.map.length) {
        // Ask for only the literal states used by this chart. Keep the local
        // ordering (including labels) for the same mapping as live readings.
        const states = row.map.map(entry => entry?.value ?? entry)
            .filter(value => ["string", "number", "boolean"].includes(typeof value))
            .map(String).filter(value => value.length > 0 && value.length <= 128);
        if (states.length) result.state_map = [...new Set(states)];
    } else if (["avg","median","min","max","first","last","sum","diff","delta"].includes(row.aggregate)) {
        result.buckets = row.buckets;
        result.aggregate_func = row.aggregate;
    }
    return result;
}
function timestamp(value) {
    return Number.isFinite(value) ? value : value ? Date.parse(value) : NaN;
}
function numeric(value, spec, unit, delta, targetUnit) {
    if (value == null) return null;
    if (spec.map.length) {
        const index = spec.map.findIndex(x => String(x?.value ?? x) === String(value));
        if (index >= 0) return index * spec.factor;
    }
    if (typeof value === "boolean") value = value ? 1 : 0;
    if (value === "on" || value === "off") value = value === "on" ? 1 : 0;
    if (typeof value === "string" && value.trim()) value = Number(value);
    if (!Number.isFinite(value)) return null;
    const scaled = convert(value, unit, targetUnit || spec.unit || unit, !!delta) * spec.factor;
    return Number.isFinite(scaled) ? scaled : null;
}
function colourAt(spec, value) {
    const stops = spec.thresholds;
    if (!stops.length || !Number.isFinite(value)) return spec.color;
    let left = stops[0];
    for (const right of stops) {
        if (value < right.value) {
            if (!spec.smoothColors || right === left || right.value === left.value) return left.color;
            let result = "#";
            for (let n = 1; n <= 5; n += 2) {
                const from = parseInt(left.color.slice(n, n + 2), 16);
                const to = parseInt(right.color.slice(n, n + 2), 16);
                result += Math.round(from + (to - from) * (value - left.value) / (right.value - left.value)).toString(16).padStart(2,"0");
            }
            return result;
        }
        left = right;
    }
    return left.color;
}
function aggregate(samples, mode) {
    if (mode === "first") return samples[0];
    if (mode === "last" || mode === "raw") return samples[samples.length - 1];
    if (mode === "min") return Math.min(...samples);
    if (mode === "max") return Math.max(...samples);
    if (mode === "delta") return Math.max(...samples) - Math.min(...samples);
    if (mode === "diff") return samples[samples.length - 1] - samples[0];
    if (mode === "median") {
        const sorted = samples.slice().sort((a,b) => a-b), mid = Math.floor(sorted.length / 2);
        return samples.length % 2 ? sorted[mid] : (sorted[mid-1] + sorted[mid]) / 2;
    }
    const sum = samples.reduce((a,b) => a+b, 0);
    return mode === "sum" ? sum : sum / samples.length;
}

function convert(value, unit, target, delta) {
    if (unit === target || !["°C", "°F", "K"].includes(unit) || !["°C", "°F", "K"].includes(target)) return value;
    const c = unit === "°F" ? (value - (delta ? 0 : 32)) * 5 / 9 : unit === "K" && !delta ? value - 273.15 : value;
    return target === "°F" ? c * 9 / 5 + (delta ? 0 : 32) : target === "K" && !delta ? c + 273.15 : c;
}
function makeLine(records, spec, unit, start, end, stat, grouped) {
    const segments = [], values = [];
    let line = null, lastUnit, delta, current = -1, samples = [], stamp = 0, recordedTime, periodMs;
    const duration = Math.max(1, end - start);
    const flush = () => {
        if (!samples.length) return;
        // Each recorder statistic already represents a complete period.
        // Applying a raw-history diff or delta to one point would zero it.
        const value = stat || current < 0 ? samples[0] : aggregate(samples, spec.aggregate);
        if (Number.isFinite(value) && (!spec.log || value > 0)) {
            line.push({x:stamp, time:recordedTime, periodMs, y:spec.log ? Math.log10(value) : value, raw:value});
            values.push(value);
        }
        samples = [];
    };
    for (let i = 0; i < records.length; ++i) {
        const rec = records[i];
        const time = timestamp(rec.time);
        if (!Number.isFinite(time) || time > end) continue;
        // Keep at most one sample from before the window, at its left edge.
        if (time < start && timestamp(records[i+1]?.time) <= start) continue;
        const target = unit || rec.unit || "";
        const recorded = rec.unit || target;
        const temperature = ["°C","°F","K"].includes(recorded) && ["°C","°F","K"].includes(target);
        const scale = temperature ? target : recorded;
        const difference = stat === "change" || (!stat && spec.fixed === null && !spec.fixedValue
            && ["diff","delta"].includes(spec.aggregate));
        const relative = !!rec.temperature_delta || (difference && (!!stat || i < grouped));
        const value = !spec.unit && recorded !== target && !temperature ? null
            : numeric(stat ? rec.stats?.[stat] : rec.value, spec, recorded, relative, target);
        if (value === null || (spec.log && value <= 0) || rec.break_before
                // HA replies carry a QVariantList. In Qt 6.11 it inherits
                // Array methods but does not pass Array.isArray().
                || (stat && rec.break_stats instanceof Array && rec.break_stats.includes(stat))
                || lastUnit !== scale || delta !== (relative || difference)) {
            flush();
            line = null;
        }
        if (value === null || (spec.log && value <= 0)) continue;
        lastUnit = scale;
        delta = relative || difference;
        if (!line) {
            line = [];
            segments.push(line);
        }
        const x = Math.max(start, time);
        const bin = i < grouped ? -1 - i : Math.min(spec.buckets - 1, Math.floor((x - start) / duration * spec.buckets));
        if (current !== bin || stat || spec.aggregate === "raw") flush();
        current = bin;
        stamp = x;
        recordedTime = time;
        periodMs = stat && Number.isFinite(rec.duration_ms) && rec.duration_ms > 0 ? rec.duration_ms : 0;
        samples.push(value);
    }
    flush();
    const stats = values.length ? {minimum:Math.min(...values), maximum:Math.max(...values),
        mean:aggregate(values, "avg"), last:values[values.length - 1]} : {};
    return {spec, segments:segments.filter(s => s.length), stats, unit:unit || lastUnit || "", stat};
}
function axisOptions(c, key, index) {
    const secondary = key === "secondary";
    const suffix = secondary ? "_secondary" : "";
    const axes = list(c.yaxis);
    const apex = axes.find(a => a?.id && a.id === key) || axes[index] || {};
    const plotly = c.layout?.[secondary ? "yaxis2" : "yaxis"] || {};
    const opt = object(c.y_axis?.[key]);
    const lower = opt.lower_bound ?? c["lower_bound" + suffix] ?? apex.min ?? plotly.range?.[0] ?? c.min_y_axis ?? c.limits?.min ?? c.from;
    const upper = opt.upper_bound ?? c["upper_bound" + suffix] ?? apex.max ?? plotly.range?.[1] ?? c.max_y_axis ?? c.limits?.max ?? c.to;
    return {lower, upper, invert:opt.invert === true || apex.reversed === true,
        decimals:digits(opt.decimals ?? c[secondary ? "decimals_secondary_labels" : "decimals_primary_labels"] ?? apex.decimals ?? c.decimals),
        minRange:number(opt.min_bound_range ?? c["min_bound_range" + suffix], 0, 0, 1e15)};
}
function bound(v, log) {
    const token = typeof v === "string" ? v.trim() : v;
    const soft = typeof token === "string" && token.startsWith("~");
    const n = number(soft ? token.slice(1) : token, undefined, -1e15, 1e15);
    if (n === undefined || (log && n <= 0)) return null;
    return {value:log ? Math.log10(n) : n, hard:!soft};
}
function fitAxis(a) {
    const lower = bound(a.options.lower, a.log), upper = bound(a.options.upper, a.log);
    if (a.lo === Infinity) { a.lo = 0; a.hi = 1; }
    if (lower) a.lo = lower.hard ? lower.value : Math.min(lower.value, a.lo);
    if (upper) a.hi = upper.hard ? upper.value : Math.max(upper.value, a.hi);
    // Padding must only consume the unfixed side. An explicit pair of
    // distinct hard limits takes priority over the requested minimum span.
    const span = a.hi - a.lo;
    const minimum = Math.max(a.options.minRange, span <= 0 ? 1 : 0);
    if (span < minimum && !(span > 0 && lower?.hard && upper?.hard)) {
        if (lower?.hard) a.hi = a.lo + minimum;
        else if (upper?.hard) a.lo = a.hi - minimum;
        else {
            const pad = (minimum - span) / 2;
            a.lo -= pad;
            a.hi += pad;
        }
    }
    if (a.options.invert) [a.lo, a.hi] = [a.hi, a.lo];
}
function lastScale(points) {
    for (let i = (points?.length || 0) - 1; i >= 0; --i) {
        if (points[i]?.unit || points[i]?.temperature_delta)
            return {unit:points[i].unit || "", temperatureDelta:!!points[i].temperature_delta};
    }
    return null;
}
// Decide the axis once, from metadata alone. Both the HA request for mapped
// states and the live and recorded values must use the same scale.
function assignAxes(config, inputs) {
    const units = new Map(), keys = new Set();
    return inputs.map((input, i) => {
        const spec = config.rows[i];
        if (!spec?.visible) return null;
        const recorded = input.data ? lastScale(input.live) || lastScale(input.data.points) : null;
        const unit = spec.unit || input.unit || recorded?.unit || "";
        const delta = input.temperatureDelta || recorded?.temperatureDelta;
        const scale = unit + (delta ? ":delta" : "") + (spec.log ? ":log" : "");
        let key = spec.axis || (spec.shared ? "primary" : units.get(scale));
        if (!key) key = !keys.has("primary") ? "primary" : !keys.has("secondary") ? "secondary" : "unit" + keys.size;
        keys.add(key);
        if (!units.has(scale)) units.set(scale, key);
        return {key, unit};
    });
}
function layout(config, inputs, now, placement) {
    const lines = [], axes = [];
    const assigned = placement || assignAxes(config, inputs);
    let end = 0, start = Infinity, incomplete = false;
    for (const input of inputs) {
        const a = timestamp(input.data?.start), b = timestamp(input.data?.end);
        if (Number.isFinite(a) && Number.isFinite(b) && b > a) {
            start = Math.min(start, a);
            end = Math.max(end, b);
            if (Math.abs((b - a) / 3600000 - config.hours) > 0.02) incomplete = true;
        }
        if (input.live?.length) end = Math.max(end, input.live[input.live.length - 1].time);
    }
    if (!end) end = now;
    if (!Number.isFinite(start)) start = end - config.hours * 3600000;
    start = Math.max(start, end - config.hours * 3600000);
    for (let i = 0; i < inputs.length; ++i) {
        const input = inputs[i];
        const row = config.rows[i];
        if (!row?.visible || !assigned[i]) continue;
        const {key, unit} = assigned[i];
        const spec = key === "secondary" && row.secondary ? row.secondary : row;
        const data = input.data || {};
        let records = list(data.points);
        if (data.start && ((spec.attribute && data.attribute !== spec.attribute)
                || (config.period && config.period !== data.period))) {
            records = [];
            incomplete = true;
        }
        const grouped = data.aggregate_func === spec.aggregate ? records.length : 0;
        if (input.live?.length && !config.period) records = records.concat(input.live);
        const reference = spec.fixed !== null || spec.fixedValue;
        if (reference) {
            const value = spec.fixed ?? input.value;
            const refUnit = spec.fixed !== null ? spec.unit : input.recordedUnit;
            records = [start, end].map(time => ({time, value, unit:refUnit, temperature_delta:input.temperatureDelta}));
        }
        const axisId = key + (spec.log ? ":log" : "");
        let axis = axes.find(a => a.id === axisId);
        if (!axis) {
            axis = {key, id:axisId, lo:Infinity, hi:-Infinity, unit, log:spec.log,
                color:spec.color, options:axisOptions(config.card, key, axes.length)};
            axes.push(axis);
        }
        if (axis.unit !== unit) axis.unit = "";
        // A reference is a single horizontal line, including on statistics
        // charts with several aggregations. It never has recorder statistics.
        const stats = config.period && !reference ? config.statTypes : [""];
        for (const stat of stats) {
            const line = makeLine(records, spec, unit, start, end, stat, reference ? records.length : grouped);
            line.axis = axis;
            line.index = i;
            for (const segment of line.segments) {
                for (const pt of segment) {
                    axis.lo = Math.min(axis.lo, pt.y);
                    axis.hi = Math.max(axis.hi, pt.y);
                }
            }
            if (spec.bar && !spec.log) {
                axis.lo = Math.min(axis.lo, spec.baseline);
                axis.hi = Math.max(axis.hi, spec.baseline);
            }
            lines.push(line);
        }
    }
    for (const a of axes) fitAxis(a);
    return {start, end, lines, axes, incomplete, hasData:lines.some(line => line.segments.length > 0)};
}
function xAt(t, model, width) { return width * (t - model.start) / Math.max(1, model.end - model.start); }
function stepMs(line, config, model) {
    // Older integrations send only the beginning of a statistics period.
    const hours = line.stat ? ({"5minute":1/12, hour:1, day:24, week:168, month:720, year:8760})[config.period] : 0;
    return hours ? hours * 3600000 : (model.end - model.start) / line.spec.buckets;
}
function barBox(point, line, config, model, width, barIndex, barCount) {
    const span = Math.max(1, model.end - model.start);
    const step = Math.max(1, width * (point.periodMs || stepMs(line, config, model)) / span);
    const gap = Math.min(step - 1, config.barSpace);
    const w = Math.max(1, (step - gap) / Math.max(1, barCount));
    // Clamp a group as a whole. Clamping each bar independently stacks
    // neighbouring series on top of each other at either end of the plot.
    const x = line.stat ? xAt(point.time, model, width) + gap / 2 + w * barIndex
        : Math.max(0, Math.min(width - w * barCount, xAt(point.x, model, width) - w * barCount / 2)) + w * barIndex;
    return {x, w};
}
function yAt(value, axis, height) {
    return 3 + (axis.hi - value) / (axis.hi - axis.lo) * Math.max(0, height - 6);
}
function nearest(line, stamp, tolerance, barPeriod) {
    let best, distance = Infinity;
    for (const segment of line.segments) {
        const last = segment[segment.length - 1];
        if (stamp < segment[0].x - tolerance || stamp > last.x + (barPeriod ? last.periodMs || barPeriod : tolerance)) continue;
        let lo = 0, hi = segment.length;
        while (lo < hi) {
            const mid = (lo + hi) >> 1;
            if (segment[mid].x < stamp) lo = mid + 1;
            else hi = mid;
        }
        for (let j = Math.max(0, lo - 1); j <= Math.min(segment.length - 1, lo); ++j) {
            if (barPeriod) {
                const point = segment[j];
                if (stamp >= point.time && stamp < point.time + (point.periodMs || barPeriod)) return point;
                continue;
            }
            const gap = Math.abs(segment[j].x - stamp);
            if (gap <= tolerance && gap < distance) { distance = gap; best = segment[j]; }
        }
    }
    return best;
}
