.pragma library
// Year On Record: what the pages (YorPage), the share card (YorCard) and the story (YorStory) all use.

// Rich texts are runs {t, s?}; plain strings pass through.
function plain(v) {
    if (v === undefined || v === null) return "";
    return typeof v === "string" ? v : Array.from(v).map(r => r.t || "").join("");
}
function esc(s) { return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
// A display line doesn't break a short word at its hyphen ("mid-nineties" stays whole); a long double name may break there.
function whole(s) { return s.replace(/\S*-\S+/g, w => w.length <= 14 ? w.replace(/-(?=\S)/g, "-\u2060") : w); }
// How much smaller a display line is set for a very long word or a very long text.
function shrink(s, cjk) {
    const word = cjk ? 0 : s.split(/[\s-]+/).reduce((n, w) => Math.max(n, w.length), 0);
    return Math.max(0.5, Math.min(1, 13 / Math.max(13, word), Math.sqrt(75 / Math.max(75, s.length))));
}
function html(runs, accent) {
    return Array.from(runs).map(r => r.s ? '<font color="' + accent + '">' + whole(esc(r.t || "")) + "</font>" : whole(esc(r.t || ""))).join("");
}
// A share card speaks for its owner: "Your Year" reads "My Year" there, everything else keeps its words.
function mine(text) { return String(text || "").replace(/\bYour Year\b/g, "My Year"); }
function fileName(year, eyebrow) {
    return "Year On Record " + year + " - " + mine(eyebrow).replace(/[\/\\:*?"<>|\x00-\x1f]/g, " ").replace(/\s+/g, " ").trim() + ".png";
}

// Each page's colours, from the theme's roles. `soft` is quieter text, `accent` figures and marks, `fill` a tonal box on the page,
// `deco` the big shape behind it. `t` is Theme; the containers are the palette's own, bright as they are (t.color).
var schemes = {
    opening: "primary", timeWellSpent: "bold", topArtist: "tertiary", soundedLike: "surface", yourComposer: "secondary",
    creditedPerformer: "primary", genres: "surface", shelf: "tertiary", startToFinish: "secondary", biggestMonth: "boldTertiary",
    soundOfYourYear: "primary", topAlbums: "surface", topTracks: "tertiary", forNext: "primary", endCredits: "credits"
};
function scheme(kind, t) {
    function make(bg, fg, accent, onAccent) {
        return { bg: bg, fg: fg, soft: Qt.alpha(fg, 0.8), accent: accent, onAccent: onAccent, fill: Qt.alpha(accent, 0.13), deco: Qt.alpha(accent, 0.09) };
    }
    const which = schemes[kind] || "primary";
    if (!t.isLightMode) {
        // In the dark a page is the surface with a tint of its role; the accent is the lighter colour of the role's pair, since a
        // palette may have either of them pale.
        if (which === "surface") return dark(t.surface, 0, t.primary, t.color("primary_container"));
        if (which === "credits") return dark(t.surfaceContainerLowest, 0, t.primary, t.color("primary_container"));
        if (which === "secondary") return dark(t.surface, 0.16, t.secondary, t.color("secondary_container"));
        const tertiary = which === "tertiary" || which === "boldTertiary";
        return dark(t.surface, which.startsWith("bold") ? 0.3 : 0.16, tertiary ? t.tertiary : t.primary, tertiary ? t.color("tertiary_container") : t.color("primary_container"));
    }
    switch (which) {
    case "bold": return make(t.primary, t.onPrimary, t.color("primary_container"), t.color("on_primary_container"));
    case "boldTertiary": return make(t.tertiary, t.onTertiary, t.color("tertiary_container"), t.color("on_tertiary_container"));
    case "tertiary": return make(t.color("tertiary_container"), t.color("on_tertiary_container"), t.tertiary, t.onTertiary);
    case "secondary": return make(t.color("secondary_container"), t.color("on_secondary_container"), t.secondary, t.onSecondary);
    case "surface": return make(t.surface, t.onSurface, t.primary, t.onPrimary);
    case "credits": return make(t.inverseSurface, t.inverseOnSurface, t.inversePrimary, t.inverseSurface);
    default: return make(t.color("primary_container"), t.color("on_primary_container"), t.primary, t.onPrimary);
    }
    function dark(base, amount, role, container) {
        const colour = c => Math.max(c.r, c.g, c.b) - Math.min(c.r, c.g, c.b);
        const pale = [role, container].filter(c => c.hslLightness > 0.6);
        const accent = pale.length === 2 ? (colour(container) > colour(role) ? container : role) : pale[0] || role;
        return make(amount ? Qt.tint(base, Qt.alpha(accent, amount)) : base, t.onSurface, accent, t.surfaceContainerLowest);
    }
}

// Lays n square tiles into w x h. With `heroes` the first few take two by two cells in the corners, as many as make the block
// come out full. Returns {cell, w, h, tiles: [{x, y, size}]} in the tiles' order.
function wall(n, w, h, gap, heroes, maxCell) {
    let best = null;
    for (let c = 1; c <= Math.min(n + 9, 16); ++c) {
        for (let b = 0; b <= (heroes ? Math.min(4, n - 1) : 0); ++b) {
            const cells = n + 3 * b, r = Math.ceil(cells / c), full = cells % c === 0;
            if (b > 0 && (!full || c < 3 || r < 2) || b === 2 && c < 4 && r < 4 || b >= 3 && (c < 4 || r < 4)) continue;
            const cell = Math.min((w - gap * (c - 1)) / c, (h - gap * (r - 1)) / r, maxCell || 1e9);
            const score = cell * (full ? 1 : 0.85) * (b > 0 ? 1.35 : 1);
            if (cell > 0 && (!best || score > best.score + 0.01)) best = { c: c, r: r, b: b, cell: Math.floor(cell), score: score };
        }
    }
    if (!best) return { cell: 0, w: 0, h: 0, tiles: [] };
    const at = i => i * (best.cell + gap), taken = {}, tiles = [];
    const corners = [[0, 0], [best.c - 2, best.r - 2], [best.c - 2, 0], [0, best.r - 2]];
    for (let i = 0; i < best.b; ++i) {
        const x = corners[i][0], y = corners[i][1];
        for (const p of [[0, 0], [1, 0], [0, 1], [1, 1]]) taken[(x + p[0]) + "," + (y + p[1])] = true;
        tiles.push({ x: at(x), y: at(y), size: best.cell * 2 + gap });
    }
    for (let y = 0; y < best.r; ++y)
        for (let x = 0; x < best.c && tiles.length < n; ++x)
            if (!taken[x + "," + y]) tiles.push({ x: at(x), y: at(y), size: best.cell });
    return { cell: best.cell, w: at(best.c) - gap, h: at(best.r) - gap, tiles: tiles };
}

// The months from `from` to `through` ("2026-01-03"): [{name, blanks, days: [played, or null outside the range]}].
function months(cal, firstDay) {
    if (!cal || !cal.from || !cal.through) return [];
    const names = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    const lit = {}, a = cal.from.split("-").map(Number), z = cal.through.split("-").map(Number), out = [];
    Array.from(cal.played || []).forEach(d => lit[d] = true);
    for (let y = a[0], m = a[1]; y < z[0] || y === z[0] && m <= z[1]; m === 12 ? (++y, m = 1) : ++m) {
        const days = [];
        for (let d = 1; d <= new Date(y, m, 0).getDate(); ++d) {
            const iso = y + "-" + String(m).padStart(2, "0") + "-" + String(d).padStart(2, "0");
            days.push(iso < cal.from || iso > cal.through ? null : !!lit[iso]);
        }
        out.push({ name: names[m - 1], blanks: (new Date(y, m - 1, 1).getDay() - firstDay + 7) % 7, days: days });
    }
    return out;
}
