import QtQuick
import "EditUtil.js" as U
import LoomKirigami

// The state of one open single editor (album, track, artist, composer, composition): what the Core sent (`info`, Roon.editInfo)
// and what the user changed so far (`edits`: key -> the shape editSave takes). Only what differs from what was loaded is kept,
// so Save sends the changed fields and nothing else (Roon saves a unit only when it changed).
//   unit:  { pref: "edit", value } | { pref: "meta" | "file" | "base" } | { pref: "edit", upload: { path | data } }
//   list:  { values: [...], pref? }
QtObject {
    id: s
    property var info: ({})
    property var edits: ({})
    property var discEdits: ({})            // mediaNumber -> { title?, releaseDate?, artwork?, link?, memberAlbumId? }
    property var typeAhead: ({})            // test hook: field key -> text typed into its autocomplete box
    property string importMode: ""          // "creation" | "modification": the import date set from the file (tracks)
    property var trackPrefs: ({})           // album: the preferences for the album's tracks (Metadata preference, "Set preference for the tracks")
    property string kind: "album"
    property string oid: ""

    readonly property bool dirty: Object.keys(edits).length > 0 || Object.keys(discEdits).length > 0 || importMode !== "" || Object.keys(trackPrefs).length > 0
    readonly property bool valid: checkValid()
    readonly property var skipped: ["hidden", "rating"]    // hidden is the Options buttons; Roon has no rating field in its editor
    readonly property var keys: ((info.order || []).filter(k => skipped.indexOf(k) < 0 && !(kind === "work" && k === "type")))

    function reset() { edits = ({}); discEdits = ({}); importMode = ""; trackPrefs = ({}); }
    // The keys of the tracks group (PreferencesPanel.albumTrackRows).
    function isTrackPrefKey(k) { return kind === "album" && ["trackTitle", "trackTrackNumber", "trackMediaNumber", "trackPerformanceLocation", "trackPerformanceStartDate", "trackPerformanceEndDate", "trackImportDate"].indexOf(k) >= 0; }
    function setTrackPref(k, v) {
        const p = Object.assign({}, trackPrefs);
        if (v === "") delete p[k]; else p[k] = v;
        trackPrefs = p;
    }
    function unit(k) { return info[k] || ({}); }
    function isList(k) { const t = unit(k).kind; return t === "strings" || t === "performers" || t === "credits"; }

    // ---- units
    function pref(k) { const e = edits[k]; return e ? e.pref : (unit(k).preference || "edit"); }
    function layerOf(u, p) { return p === "file" ? u.file : p === "meta" ? u.meta : u.base; }
    function value(k) {
        const u = unit(k), e = edits[k];
        if (!e)
            return u.value;
        if (e.pref === "edit")
            return e.value;
        const first = layerOf(u, e.pref);
        if (!U.blank(first))
            return first;
        const other = layerOf(u, e.pref === "file" ? "meta" : "file");
        return !U.blank(other) ? other : u.value;
    }
    function setUnit(k, p, v) {
        if (isList(k) || info[k] === undefined)
            return;
        const u = unit(k), e = Object.assign({}, edits);
        if (p === "edit" && v === undefined && u.kind !== "grouping") {
            const was = edits[k];
            v = was && was.pref === "edit" ? was.value : (u.preference === "edit" ? u.value : value(k));
        }
        if (u.kind === "grouping")
            v = undefined;
        const orig = u.preference || "edit";
        if (p === orig && (p !== "edit" || u.kind === "grouping" || U.same(v, u.value)))
            delete e[k];
        else
            e[k] = p === "edit" ? (v === undefined ? { pref: "edit" } : { pref: "edit", value: v }) : { pref: p };
        edits = e;
    }
    function uploadImage(k, upload) {
        const e = Object.assign({}, edits);
        e[k] = { pref: "edit", upload: upload };
        edits = e;
    }
    // The checkmark of a field: back to what was loaded, or, when the unit was edited before, to the best layer.
    function revertUnit(k) {
        const u = unit(k);
        if ((u.preference || "edit") !== "edit") {
            const e = Object.assign({}, edits);
            delete e[k];
            edits = e;
        } else {
            setUnit(k, u.hasMeta ? "meta" : u.hasFile ? "file" : u.canBase ? "base" : "edit");
        }
    }
    function canRevert(k) { return pref(k) === "edit" && (!!edits[k] || (unit(k).preference === "edit" && (unit(k).hasMeta || unit(k).hasFile || unit(k).canBase))); }

    // ---- lists
    function listValues(k) { const e = edits[k]; return e ? e.values : (unit(k).values || []); }
    function listPref(k) { const e = edits[k]; return e && e.pref ? e.pref : unit(k).preference; }
    function setList(k, values, p) {
        const u = unit(k), e = Object.assign({}, edits);
        const origPref = u.preference;
        // A list with layers (labels) always says which layer it was edited on, or loomd would assume Prefer Roon.
        if (p === undefined)
            p = origPref;
        if (U.sameList(u.kind, values, u.values) && (p === undefined || p === origPref))
            delete e[k];
        else
            e[k] = p === undefined ? { values: values } : { values: values, pref: p };
        edits = e;
    }
    function listAdd(k, element) {
        const cur = listValues(k);
        if (U.indexOfElement(unit(k).kind, cur, element) >= 0)
            return;
        setList(k, cur.concat([element]), edits[k] ? edits[k].pref : undefined);
    }
    function listRemove(k, element) {
        const kd = unit(k).kind, key = U.elementKey(kd, element);
        setList(k, listValues(k).filter(x => U.elementKey(kd, x) !== key), edits[k] ? edits[k].pref : undefined);
    }
    // Labels: "Prefer Roon data" / "Prefer file data" shows that layer's labels with the base ones (loomd works out the rest).
    function setLabelsPref(k, p) {
        const u = unit(k);
        setList(k, U.unique("strings", (u.base || []).concat(p === "file" ? (u.file || []) : (u.meta || []))), p);
    }

    // ---- validity
    function unitError(k) {
        const e = edits[k], u = unit(k);
        if (!e || e.pref !== "edit" || e.upload)
            return "";
        const v = e.value;
        switch (u.kind) {
        case "string": return u.required && String(v === undefined || v === null ? "" : v).trim() === "" ? "can't be empty" : "";
        case "date": return U.dateOk(v) ? "" : "date";
        case "datetime": return U.dateTimeOk(v) ? "" : "date and time";
        case "image": return U.blank(v) ? "image" : "";
        case "int": return U.blank(v) ? (u.required ? "can't be empty" : "") : (isNaN(Number(v)) ? "number" : "");
        }
        return "";
    }
    function checkValid() {
        for (const k of Object.keys(edits))
            if (unitError(k) !== "")
                return false;
        return true;
    }

    // ---- discs (Roon's "Disc metadata")
    function setDisc(n, patch) {
        const d = Object.assign({}, discEdits);
        d[n] = Object.assign({}, d[n] || {}, patch);
        discEdits = d;
    }
    function dropDisc(n) {
        const d = Object.assign({}, discEdits);
        delete d[n];
        discEdits = d;
    }

    // ---- what editSave gets
    function toSend(k) {
        const e = edits[k], u = unit(k);
        if (u.kind === "performers")
            return { values: e.values.map(U.sendPerformer) };
        if (u.kind === "credits")
            return { values: e.values.map(c => ({ performer: U.sendPerformer(c.performer || {}), role: c.role })) };
        if (u.kind === "strings")
            return e.pref ? { values: e.values, pref: e.pref } : { values: e.values };
        if (e.pref === "edit" && e.upload)
            return { pref: "edit", upload: e.upload };
        if (e.pref === "edit" && e.value !== undefined) {
            let v = e.value;
            if (u.kind === "int")
                v = U.blank(v) ? null : Number(v);
            else if (u.kind === "string" || u.kind === "date")
                v = String(v === null ? "" : v).trim();
            return { pref: "edit", value: v };
        }
        return { pref: e.pref };
    }
    function buildSave() {
        const fields = {};
        for (const k of Object.keys(edits))
            if (!(k === "importDate" && importMode !== ""))
                fields[k] = toSend(k);
        const a = { kind: kind, oid: oid, fields: fields };
        const nums = Object.keys(discEdits);
        if (nums.length > 0)
            a.discs = nums.map(n => { const d = Object.assign({ mediaNumber: Number(n) }, discEdits[n]); delete d.memberTitle; return d; });
        if (importMode !== "")
            a.importDate = importMode;
        if (Object.keys(trackPrefs).length > 0)
            a.prefs = trackPrefs;     // editSave on one album takes prefs as the multi editor does
        return a;
    }
}
