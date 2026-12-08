import QtQuick
import LoomKirigami

// What a page has ticked for Roon's selection bar. A page owns one, draws its rows from isPicked() and hands it to its
// SelectionBar, which sends the selection to loomd and draws what the Core says.
//   picked   oid -> { i: the row's place in the view, alt: the oid play and the menu use (a playlist row's track), extra: a key the
//            single-item menu wants (an album's key) }
//            Roon keeps a selection in view order, never click order, so ordered() sorts by `i`.
//   all      Select all on a paged browser: the Core holds the whole query, `except` the rows deselected after it.
//   page     the paged browser's name (albums, tracks, artists, composers, works, history); "" for a list held in memory.
//   provider function() -> [{oid, i, alt}] for a list in memory (its Select all ticks every row).
QtObject {
    id: root
    property string page: ""
    property bool active: false
    property bool all: false
    property var picked: ({})
    property var except: ({})
    property int revision: 0
    property var provider: null
    readonly property int localCount: Object.keys(picked).length
    readonly property bool has: all || localCount > 0

    function isPicked(oid) {
        const k = String(oid === undefined || oid === null ? "" : oid);
        return k !== "" && (all ? !except[k] : !!picked[k]);
    }
    function toggle(oid, index, alt, extra) {
        const k = String(oid === undefined || oid === null ? "" : oid);
        if (k === "")
            return;
        active = true;
        if (all) {
            const e = Object.assign({}, except);
            if (e[k]) delete e[k]; else e[k] = true;
            except = e;
        } else {
            const p = Object.assign({}, picked);
            if (p[k]) delete p[k]; else p[k] = { i: Number(index) || 0, alt: alt === undefined || alt === null || alt === "" ? k : String(alt), extra: extra === undefined || extra === null ? "" : String(extra) };
            picked = p;
        }
        revision++;
    }
    function selectAll() {
        active = true;
        if (page !== "") {
            all = true;
            picked = ({});
            except = ({});
        } else if (provider) {
            const p = {};
            const list = provider();
            for (let n = 0; n < list.length; n++) {
                const k = String(list[n].oid || "");
                if (k !== "")
                    p[k] = { i: list[n].i, alt: list[n].alt ? String(list[n].alt) : k, extra: list[n].extra ? String(list[n].extra) : "" };
            }
            picked = p;
        }
        revision++;
    }
    function selectNone() {
        all = false;
        picked = ({});
        except = ({});
        revision++;
    }
    function end() {
        active = false;
        selectNone();
    }
    function sorted() {
        const p = picked;
        return Object.keys(p).sort((a, b) => p[a].i - p[b].i);
    }
    // The selection as the calls take it: {oids} in view order, or {page, all: true, except}.
    function args() {
        return all ? { page: page, all: true, except: Object.keys(except) } : { oids: sorted() };
    }
    // The same for what plays and what the menu opens on (a playlist row: its track; a history row: its track).
    function altArgs() {
        if (all)
            return args();
        const p = picked;
        return { oids: sorted().map(k => p[k].alt) };
    }
}
