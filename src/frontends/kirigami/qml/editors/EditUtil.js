.pragma library

// Small helpers of Roon's editors (edit.broo's date helper, element identity of the lists, "same value" checks).

// "YYYY", "YYYY-MM" or "YYYY-MM-DD" (the date helper's three boxes); an empty text clears the field.
function dateOk(s) {
    s = String(s === undefined || s === null ? "" : s);
    if (s === "")
        return true;
    const m = s.match(/^(\d{4})(?:-(\d{2})(?:-(\d{2}))?)?$/);
    if (!m || Number(m[1]) < 1)
        return false;
    if (m[2] !== undefined && (Number(m[2]) < 1 || Number(m[2]) > 12))
        return false;
    if (m[3] !== undefined && (Number(m[3]) < 1 || Number(m[3]) > 31))
        return false;
    return true;
}

// "YYYY-MM-DDTHH:MM:SS": the import date, every part required.
function dateTimeOk(s) {
    const m = String(s || "").match(/^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2}):(\d{2})$/);
    if (!m)
        return false;
    return Number(m[1]) >= 1 && Number(m[2]) >= 1 && Number(m[2]) <= 12 && Number(m[3]) >= 1 && Number(m[3]) <= 31
        && Number(m[4]) <= 23 && Number(m[5]) <= 59 && Number(m[6]) <= 59;
}

function blank(v) { return v === undefined || v === null || v === ""; }

function same(a, b) {
    if (blank(a) && blank(b))
        return true;
    if (typeof a === "object" && typeof b === "object" && a && b)
        return JSON.stringify(a) === JSON.stringify(b);
    return a === b;
}

// How a list element is told apart (loomd's elementKey): strings by text, performers by id (or name when created
// here), credits by performer and role.
function performerKey(p) {
    p = p || {};
    return (p.id !== undefined && p.id !== null && String(p.id) !== "") ? "#" + p.id : "~" + String(p.name || "");
}
function elementKey(kind, e) {
    if (kind === "credits")
        return performerKey(e.performer) + "|" + String(e.role || "");
    if (kind === "performers")
        return performerKey(e);
    return String(e);
}
function indexOfElement(kind, list, e) {
    const k = elementKey(kind, e);
    for (let i = 0; i < (list || []).length; ++i)
        if (elementKey(kind, list[i]) === k)
            return i;
    return -1;
}
function sameList(kind, a, b) {
    a = a || [];
    b = b || [];
    if (a.length !== b.length)
        return false;
    for (const e of a)
        if (indexOfElement(kind, b, e) < 0)
            return false;
    return true;
}
function unique(kind, list) {
    const out = [];
    for (const e of list || [])
        if (indexOfElement(kind, out, e) < 0)
            out.push(e);
    return out;
}

// A date text for people: "2026-10" stays as it is, "" becomes "No value set" at the caller.
function parseDate(s) {
    const m = String(s || "").match(/^(\d{1,4})(?:-(\d{1,2})(?:-(\d{1,2}))?)?(?:[T ](\d{1,2}):(\d{1,2}):(\d{1,2}))?$/);
    return m ? [m[1] || "", m[2] || "", m[3] || "", m[4] || "", m[5] || "", m[6] || ""] : ["", "", "", "", "", ""];
}
function pad2(s) { s = String(s); return s.length === 1 ? "0" + s : s; }
function composeDate(parts, withTime) {
    const y = parts[0], m = parts[1], d = parts[2];
    if (!withTime) {
        if (y === "" && m === "" && d === "")
            return "";
        if (m === "" && d === "")
            return y;
        return y + "-" + (m === "" ? "" : pad2(m)) + (d === "" ? "" : "-" + pad2(d));
    }
    if (parts.every(p => p === ""))
        return "";
    return [y, m === "" ? "" : pad2(m), d === "" ? "" : pad2(d)].join("-") + "T"
        + [parts[3] === "" ? "" : pad2(parts[3]), parts[4] === "" ? "" : pad2(parts[4]), parts[5] === "" ? "" : pad2(parts[5])].join(":");
}

function groupingText(g) {
    if (!g)
        return "";
    const t = Number(g.trackCount || 0), p = Number(g.performanceCount || 0);
    return t + (t === 1 ? " track" : " tracks") + (p > 0 ? ", " + p + (p === 1 ? " performance" : " performances") : "");
}

function plural(n, one, many) { return n + " " + (n === 1 ? one : many); }

// "Edit credits" summary: "N credits", "N removed", "N credits added" (edit.broo).
function creditsSummary(original, now) {
    const kind = "credits";
    let removed = 0, added = 0;
    for (const c of original || [])
        if (indexOfElement(kind, now, c) < 0)
            ++removed;
    for (const c of now || [])
        if (indexOfElement(kind, original, c) < 0)
            ++added;
    const n = (original || []).length;
    const parts = [n === 1 ? "1 credit" : n + " credits"];
    if (removed > 0)
        parts.push(removed + " removed");
    if (added > 0)
        parts.push(added === 1 ? "1 credit added" : added + " credits added");
    return parts.join(", ");
}

// A picked row of the artist picker as a list element.
function performerOf(row) {
    return { id: String(row.key || row.id || ""), name: row.name || "", oid: String(row.oid || ""), image: row.image || "" };
}

// What goes to loomd for a performer element: {id} or {name} (a created artist).
function sendPerformer(p) {
    return (p.id !== undefined && p.id !== null && String(p.id) !== "") ? { id: String(p.id) } : { name: String(p.name || "") };
}
