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

// "Popularity" keeps loomd's order (most popular first), "Release date" and "Title" are sorted here.
function sortAlbums(rows, sort, ascending) {
    var list = (rows || []).slice();
    if (sort === "Release date")
        list.sort(function (a, b) { return dateOf(a) - dateOf(b); });
    else if (sort === "Title")
        list.sort(function (a, b) { return String(a.title || "").localeCompare(String(b.title || "")); });
    return ascending === (sort === "Popularity") ? list.reverse() : list;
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

// The "For you" nudge's second line (Roon's strip_foryou_cta texts). `fy` is artistExtras.essentials.forYou:
// headline and clumpLabel name what the tracks share (an album, a decade, "your favorites", nothing).
function forYouLine(fy) {
    if (!fy) return "";
    var n = Number(fy.count) || (fy.tracks || []).length;
    if (n <= 0) return "";
    var label = String(fy.clumpLabel || fy.headline || "");
    var s = n === 1 ? "1 track" : n + " tracks";
    var verb = n === 1 ? "hasn’t" : "haven’t";
    if (/^\d{4}$/.test(label) && Number(label) % 10 === 0)
        return s + " from the " + label + "s " + verb + " been shared yet";
    if (/^\d{4}s$/.test(label))
        return s + " from the " + label + " " + verb + " been shared yet";
    if (/favorite/i.test(label))
        return (n === 1 ? "1 of your favorites hasn’t" : n + " of your favorites haven’t") + " been shared yet";
    if (label !== "")
        return s + " from “" + label + "” " + verb + " been shared yet";
    return s + " " + verb + " been shared yet";
}
