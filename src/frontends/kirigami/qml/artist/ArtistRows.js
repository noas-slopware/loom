.pragma library

// Small helpers for the artist page and its view-all pages: Roon's album-cell marks as one text line, the
// sorts of the Overview library albums, and the sentences of the Essentials "For you" nudge.

// Roon's marks on an album cell (component_all_albums): Album pick, Favorite, Banned, MQA, Live, Compilation, Bootleg,
// Multi-disc set, No artwork.
function marks(r) {
    var out = [];
    if (r.isPick) out.push("Album pick");
    if (r.favorite) out.push("Favorite");
    if (r.banned) out.push("Banned");
    if (/MQA/i.test(String(r.formatName || r.format || ""))) out.push("MQA");
    if (r.isLive) out.push("Live");
    if (r.isCompilation || r.compilation) out.push("Compilation");
    if (r.isBootleg) out.push("Bootleg");
    if (Number(r.mediaCount) > 1) out.push("Multi-disc set");
    if (!r.image) out.push("No artwork");
    return out;
}

// The line under a cell: the format Roon's album display gives, then the marks.
function cellDetail(r, withMarks) {
    var parts = [];
    var base = r.format || r.detail || "";
    if (base) parts.push(base);
    if (withMarks) parts = parts.concat(marks(r));
    return parts.join(" · ");
}

function dateOf(r) {
    var s = String(r.originalReleaseDate || r.releaseDate || r.date || r.year || "");
    if (s === "") return 0;
    var t = Date.parse(s);
    if (!isNaN(t)) return t;
    var y = parseInt(s, 10);
    return isNaN(y) ? 0 : Date.UTC(y, 0, 1);
}

// Roon's default direction per sort: Popularity descending, the others ascending.
function defaultAscending(sort) { return sort !== "Popularity"; }

function matches(r, text) {
    var t = String(text || "").trim().toLowerCase();
    if (t === "") return true;
    return [r.title, r.name, r.artist, r.subtitle, r.albumTitle, r.performedBy, r.composedBy].some(function (x) {
        return x && String(x).toLowerCase().indexOf(t) >= 0;
    });
}

function plural(n, one, many) { return n + " " + (n === 1 ? one : many); }

