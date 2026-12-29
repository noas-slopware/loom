.pragma library

// Lyrics layout and timing for LyricsView / LyricsLine.
// Adapted from Dux Modular Shell (MIT): Modules/DDash/Media/LyricsModel.js, and prepare() from
// Services/LyricsController.qml prepareLines(). Times are seconds.

// The lyrics motion constants (DashMetrics.qml lyrics*).
var lineInactiveScale = 0.8;
var lineInactiveAlpha = 0.4;
var restAlpha = 0.35;
// The soft lead ahead of the sweep's edge as a share of the row height.
var sweepLead = 0.9;
// Seconds of cue time the sweep's edge is averaged over, so a word sung in a few frames still glides.
var sweepWindow = 0.24;
var lineLinger = 500;
// A line moves into the centre over this share of the seconds since the line before it, within the bounds.
var moveShare = 0.3;
var moveMin = 0.4;
var moveMax = 1;
// Share of its move a line is on its way before it starts, so it is sung in place.
var lineLeadIn = 0.4;
// A clock that steps back less than this right after the centre advanced keeps the new row.
var followBackstepSlack = 1.5;
// A seek scrolls to the line on a critically damped spring that settles in about ten time constants.
var seekScrollDuration = 650;
var scrollRate = 10000 / seekScrollDuration;
// Rows catch up one after another, each a share of the move behind its neighbour.
var trackPushShare = 0.06;
var trackMaxPush = 5;
// A critically damped spring that settles over the move, fitted as a bezier: a gentle start,
// so a row that follows its neighbour a step later never closes onto it, and a long settle.
var trackCurve = [0.25, 0.3, 0.13, 1, 1, 1];
var breakGap = 5;
var breakIndicatorScale = 1.2;
var edgeFadeRatio = 0.2;

// Roon.lyrics.lines ([{ms, endMs, text, words: [{ms, endMs, text}], voice, background}]) as the shell's line
// groups: parts sung at the same moment share a group, each group paces its move to the time since the one
// before it. trackLength (seconds, 0 when unknown) ends the last line.
function prepare(lines, trackLength) {
    const parts = [];
    for (let i = 0; i < lines.length; i++) {
        const l = lines[i];
        const t = Number(l.ms) / 1000;
        if (!Number.isFinite(t) || t < 0)
            continue;
        const e = Number(l.endMs) > Number(l.ms) ? Number(l.endMs) / 1000 : 0;
        const text = String(l.text || "");
        const words = [];
        const ws = l.words || [];
        for (let k = 0; k < ws.length; k++) {
            const w = ws[k];
            const wt = Number(w.ms) / 1000;
            words.push({ t: wt, e: Number(w.endMs) > Number(w.ms) ? Number(w.endMs) / 1000 : wt, x: String(w.text || "") });
        }
        // Words only count when they spell the line (the shell's wordsFor()).
        const spelled = words.length > 0 && words.every(w => w.t >= t) && words.map(w => w.x).join("") === text;
        parts.push({ t: t, e: e, x: text, w: spelled ? words : [], voice: String(l.voice || 0), background: !!l.background });
    }
    parts.sort((a, b) => a.t - b.t);
    const singers = [...new Set(parts.filter(p => !p.background).map(p => p.voice))];
    const nextStarts = new Map();
    for (let i = parts.length - 1; i >= 0; i--) {
        const part = parts[i];
        const lane = part.voice + "\u0000" + part.background;
        const following = nextStarts.get(lane);
        const next = following && following.t === part.t ? following.next : following ? following.t : Infinity;
        const cues = part.w.slice().sort((a, b) => a.t - b.t);
        const last = cues[cues.length - 1];
        part.open = part.e <= part.t && !(last && last.e > last.t);   // an end nobody gave
        if (part.e <= part.t) {
            const trackEnd = trackLength > part.t ? trackLength : Infinity;
            part.e = last && last.e > last.t ? Math.max(...cues.map(word => word.e)) : next > part.t ? Math.min(next, trackEnd) : trackEnd;
        }
        if (last && part.e <= last.t)
            part.e = next > last.t ? next : Infinity;
        if (next > part.t)
            part.e = Math.min(part.e, next);
        nextStarts.set(lane, { t: part.t, next: next });
        const singerIndex = singers.indexOf(part.voice);
        part.voiceIndex = Math.max(0, singerIndex);
        part.chorus = false;
        part.side = singers.length > 1 && singerIndex >= 0 ? (singerIndex % 2 === 0 ? -1 : 1) : 0;
    }
    // The shell groups a line with its background vocals by the provider's group number, which Roon.lyrics does not
    // keep: a background part sung while a lead part runs joins that part's group, the rest group by start time.
    const groups = new Map();
    let leadGroup = null, leadPart = null;
    for (const part of parts) {
        let key = "time:" + part.t;
        if (part.background && leadPart && part.t >= leadPart.t && part.t < leadPart.e)
            key = leadGroup;
        else if (!part.background) {
            leadGroup = key;
            leadPart = part;
        }
        let group = groups.get(key);
        if (!group) {
            group = { t: part.t, e: part.e, parts: [], x: "" };
            groups.set(key, group);
        }
        group.t = Math.min(group.t, part.t);
        group.e = Math.max(group.e, part.e);
        group.parts.push(part);
    }
    const prepared = [...groups.values()].sort((a, b) => a.t - b.t);
    for (let i = 0; i < prepared.length; i++) {
        const group = prepared[i];
        group.parts.sort((a, b) => Number(a.background) - Number(b.background) || a.t - b.t);
        group.x = group.parts.map(part => part.x).join("\n");
        const since = i > 0 ? group.t - prepared[i - 1].t : Infinity;
        group.move = Math.min(moveMax, Math.max(moveMin, since * moveShare));
    }
    return prepared;
}

// The group sung at `at` (the last one started), -1 before the first.
function indexFor(at, timeline) {
    let low = 0, high = timeline.length - 1, found = -1;
    while (low <= high) {
        const mid = (low + high) >> 1;
        if (timeline[mid].t <= at) {
            found = mid;
            low = mid + 1;
            continue;
        }
        high = mid - 1;
    }
    return found;
}

// A gap longer than breakGap seconds before a line, also before the first one, is an instrumental break.
function buildItems(lines, breakGap) {
    const items = [];
    let previousEnd = 0;
    for (let i = 0; i < lines.length; i++) {
        const line = lines[i];
        if (line.t - previousEnd > breakGap)
            items.push({
                kind: "break",
                line: i,
                t: previousEnd,
                e: line.t,
                move: line.move
            });
        items.push({
            kind: "line",
            line: i,
            t: line.t,
            e: line.e,
            move: line.move,
            group: line,
            parts: line.parts
        });
        if (Number.isFinite(line.e))
            previousEnd = Math.max(previousEnd, line.e);
    }
    return items;
}

function plainItems(lines) {
    return lines.map((text, i) => ({
                kind: "plain",
                line: i,
                text
            }));
}

// The break being played wins over the line before it, and the line moving in early wins over the break.
function centreItem(items, at, followIndex) {
    let centre = 0;
    for (let i = 0; i < items.length; i++) {
        const item = items[i];
        if (item.t > at && item.line > followIndex)
            break;
        if (item.t <= at || (item.kind === "line" && item.line <= followIndex))
            centre = i;
    }
    return centre;
}

// Cues in text order, each with its character range and an end that never runs past the next cue.
function cueSpans(part) {
    const cues = part.w ?? [];
    const byTime = cues.map(cue => cue.t).sort((a, b) => a - b);
    const spans = [];
    let offset = 0;
    for (const cue of cues) {
        const next = byTime.find(t => t > cue.t) ?? Infinity;
        spans.push({
            start: offset,
            end: offset + cue.x.length,
            t: cue.t,
            e: Math.min(part.e, next, cue.e > cue.t ? cue.e : Infinity)
        });
        offset += cue.x.length;
    }
    return spans;
}

// Character ranges of the rows the text wraps into. Text without spaces breaks between cues, and
// a token wider than a row breaks between characters.
function layoutRows(text, spans, maxWidth, measure) {
    const tokens = [];
    if (/\s/.test(text.trim())) {
        const pattern = /\S+/g;
        let match;
        while ((match = pattern.exec(text)) !== null)
            tokens.push([match.index, match.index + match[0].length]);
    } else if (spans.length > 0) {
        for (const span of spans)
            tokens.push([span.start, span.end]);
    } else {
        tokens.push([0, text.length]);
    }
    const rows = [];
    let row = null;
    for (const [start, end] of tokens) {
        if (row && measure(text.slice(row.start, end)) <= maxWidth) {
            row.end = end;
            continue;
        }
        if (row)
            rows.push(row);
        row = {
            start,
            end
        };
        while (row.end - row.start > 1 && measure(text.slice(row.start, row.end)) > maxWidth) {
            let cut = row.start + 1;
            while (cut + 1 < row.end && measure(text.slice(row.start, cut + 1)) <= maxWidth)
                cut++;
            rows.push({
                start: row.start,
                end: cut
            });
            row = {
                start: cut,
                end: row.end
            };
        }
    }
    if (row)
        rows.push(row);
    return rows.map(range => {
        const rowText = text.slice(range.start, range.end);
        return {
            text: rowText,
            width: measure(rowText),
            segments: rowSegments(text, range, spans, measure)
        };
    });
}

// The pixel stretch of each cue inside a row. A cue split over two rows splits its time in proportion.
function rowSegments(text, range, spans, measure) {
    const segments = [];
    for (const span of spans) {
        const from = Math.max(span.start, range.start);
        const to = Math.min(span.end, range.end);
        if (from >= to)
            continue;
        const length = Math.max(1, span.end - span.start);
        const duration = Number.isFinite(span.e) ? span.e - span.t : 0;
        segments.push({
            x0: measure(text.slice(range.start, from)),
            x1: measure(text.slice(range.start, to)),
            t: span.t + duration * (from - span.start) / length,
            e: span.t + duration * (to - span.start) / length
        });
    }
    return segments;
}

function partLayouts(parts, width, lead, background, gap) {
    let y = 0;
    return parts.map(part => {
        const metrics = part.background ? background : lead;
        const rows = layoutRows(part.x || "\u00a0", cueSpans(part), width, text => metrics.advanceWidth(text));
        const rowHeight = Math.ceil(metrics.lineHeight);
        const layout = {
            part,
            rows,
            rowHeight,
            font: metrics.font,
            y
        };
        y += rows.length * rowHeight + gap;
        return layout;
    });
}

function layoutsHeight(layouts, gap) {
    return layouts.reduce((sum, layout) => sum + layout.rows.length * layout.rowHeight, 0) + Math.max(0, layouts.length - 1) * gap;
}

function rowHeight(item, layouts, breakSize, padding, gap) {
    return (item.kind === "break" ? breakSize : layoutsHeight(layouts, gap)) + padding * 2;
}

// Where the fill's edge sits: each started cue sweeps across its own span over its own time, and
// without the sweep it fills at once. The soft lead runs ahead of the edge, so the row's first cue
// starts a lead's width before its glyphs and nothing is lit before it begins.
function fillEdge(segments, at, sweep, lead) {
    let edge = -lead;
    for (const segment of segments) {
        if (segment.t > at)
            continue;
        const progress = sweep && segment.e > segment.t ? Math.min(1, (at - segment.t) / (segment.e - segment.t)) : 1;
        const from = segment.x0 > 0 ? segment.x0 : -lead;
        edge = Math.max(edge, from + (segment.x1 - from) * progress);
    }
    return edge;
}

// The timing edge jumps across a word sung in a few frames and snaps to the end of one cut short.
// Averaging it over a window centred on the clock turns every jump into a glide of the window's
// length that starts half a window early, since the cue times are known ahead.
function smoothEdge(segments, at, lead, window) {
    const taps = 7;
    let edge = 0;
    let total = 0;
    for (let i = 0; i < taps; i++) {
        const weight = Math.min(i + 1, taps - i);
        edge += weight * fillEdge(segments, at + window * (i / (taps - 1) - 0.5), true, lead);
        total += weight;
    }
    return edge / total;
}

// The first strong character decides, so digits and punctuation do not count.
function isRtl(text) {
    for (let i = 0; i < text.length; i++) {
        const code = text.charCodeAt(i);
        if ((code >= 0x0590 && code <= 0x08FF) || (code >= 0xFB1D && code <= 0xFDFF) || (code >= 0xFE70 && code <= 0xFEFF))
            return true;
        if ((code >= 0x41 && code <= 0x5A) || (code >= 0x61 && code <= 0x7A) || (code >= 0xC0 && code <= 0x58F) || (code >= 0x900 && code <= 0x1FFF) || (code >= 0x2E80 && code <= 0xA4CF) || (code >= 0xAC00 && code <= 0xD7AF))
            return false;
    }
    return false;
}

// When nothing of an item is sung any more, background vocals included. An end the source didn't give counts up to the
// next item or its own last word.
function sungUntil(items, i) {
    const item = items[i];
    if (item.kind !== "line")
        return item.e;
    const next = items[i + 1]?.t ?? Infinity;
    return Math.max(...item.parts.map(part => part.open ? Math.max(Math.min(part.e, next), ...(part.w ?? []).map(cue => cue.t)) : part.e));
}

// Whether an item changes between the controller's samples: a break's ring, or words that fill. The smoothing spreads
// them half its window to either side.
function sweeping(item, at, window) {
    if (item.kind === "break")
        return true;
    return item.kind === "line" && item.parts.some(part => part.w.length > 0 && at >= sweepStart(part, window) && at < sweepEnd(part, window));
}

function sweepStart(part, window) {
    return Math.max(0, part.t - window / 2);
}

function sweepEnd(part, window) {
    return part.e + window / 2;
}
