import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's album Focus (Ctrl+G): the pinned columns "Discs", "Composers", "Performers", "Conductors", "Ensembles",
// "Producers", "Compositions" and "People", plus the heart (require_is_favorite), pick (require_is_pick) and live
// (require_is_live) filters. A value is applied as "with" (+) or flipped to "without" (-) by clicking it again, the third
// click takes it off. A Focus that hides tracks shows the counts "N tracks with ..." / "N tracks without ..." and the row
// "View complete album". accepts(track) is the filter the track list uses; revision changes whenever it does.
ColumnLayout {
    id: root
    property var album: ({})
    property var selection: ({})            // column id -> { value id -> "in" | "out" }
    property bool onlyFavorites: false
    property bool onlyPicks: false
    property bool onlyLive: false
    property int revision: 0
    readonly property var tracks: album.tracks || []
    readonly property var credited: album.credited || []
    readonly property bool active: revision >= 0 && (onlyFavorites || onlyPicks || onlyLive || Object.keys(selection).some(c => Object.keys(selection[c]).length > 0))

    function discTitle(n) {
        const h = (album.discHeaders || {})[String(n)] || ({});
        return h.title ? "Disc " + n + ": " + h.title : "Disc " + n;
    }
    // The values of one column: [{id, text, tracks: [oid]}] over the album's tracks.
    function people(list, into) {
        for (const p of list || []) {
            const k = String(p.key || p.oid || p.name);
            into.push({ id: k, text: p.name || "" });
        }
    }
    function column(id) {
        const out = {};
        const add = (vid, text, t) => {
            if (!vid || !text)
                return;
            if (!out[vid])
                out[vid] = { id: String(vid), text: text, tracks: [] };
            if (out[vid].tracks.indexOf(String(t.oid)) < 0)
                out[vid].tracks.push(String(t.oid));
        };
        const ofPeople = (key, t) => (t[key] || []).forEach(p => add(String(p.key || p.oid || p.name), p.name, t));
        for (const t of tracks) {
            if (id === "discs") add(String(Number(t.disc) || 1), discTitle(Number(t.disc) || 1), t);
            else if (id === "composers") ofPeople("composedBy", t);
            else if (id === "performers") ofPeople("performedBy", t);
            else if (id === "conductors") ofPeople("conductedBy", t);
            else if (id === "ensembles") ofPeople("ensembles", t);
            else if (id === "compositions") add(String(t.workId || ""), t.title, t);
        }
        if (id === "producers" || id === "people")
            for (const p of credited) {
                if (id === "producers" && !/produc/i.test(p.role || ""))
                    continue;
                for (const o of p.tracks || [])
                    add(String(p.key), p.name, { oid: o });
            }
        return Object.keys(out).map(k => out[k]);
    }
    readonly property var columns: [
        { id: "discs", title: "Discs" }, { id: "composers", title: "Composers" }, { id: "performers", title: "Performers" },
        { id: "conductors", title: "Conductors" }, { id: "ensembles", title: "Ensembles" }, { id: "producers", title: "Producers" },
        { id: "compositions", title: "Compositions" }, { id: "people", title: "People" }
    ].map(c => Object.assign({ values: column(c.id) }, c)).filter(c => c.values.length > 0 && (c.id === "discs" ? c.values.length > 1 : true))

    function modeOf(col, vid) { return (selection[col] || ({}))[vid] || ""; }
    // Click cycle: off -> with -> without -> off.
    function cycle(col, vid) {
        const s = Object.assign({}, selection), c = Object.assign({}, s[col] || ({}));
        const m = c[vid] || "";
        if (m === "") c[vid] = "in"; else if (m === "in") c[vid] = "out"; else delete c[vid];
        s[col] = c;
        selection = s;
        revision++;
    }
    function setPerson(key) { selection = { people: ({ [String(key)]: "in" }) }; onlyFavorites = false; onlyPicks = false; onlyLive = false; revision++; }
    function clear() { selection = ({}); onlyFavorites = false; onlyPicks = false; onlyLive = false; revision++; }

    // One column AND the others; inside a column the "with" values are alternatives, every "without" value excludes.
    function accepts(t) {
        if (onlyFavorites && !t.favorite)
            return false;
        if (onlyPicks && !t.isPick)
            return false;
        if (onlyLive && !t.isLive)
            return false;
        for (const col of columns) {
            const sel = selection[col.id] || ({});
            const ins = col.values.filter(v => sel[v.id] === "in"), outs = col.values.filter(v => sel[v.id] === "out");
            const oid = String(t.oid);
            if (ins.length > 0 && !ins.some(v => v.tracks.indexOf(oid) >= 0))
                return false;
            if (outs.some(v => v.tracks.indexOf(oid) >= 0))
                return false;
        }
        return true;
    }
    readonly property var withNames: columns.reduce((l, c) => l.concat(c.values.filter(v => modeOf(c.id, v.id) === "in").map(v => v.text)), [])
    readonly property var withoutNames: columns.reduce((l, c) => l.concat(c.values.filter(v => modeOf(c.id, v.id) === "out").map(v => v.text)), [])
    readonly property int shownCount: tracks.filter(t => accepts(t)).length
    readonly property int hiddenCount: tracks.length - shownCount

    spacing: Kirigami.Units.smallSpacing

    // The heart, pick and live filters.
    Flow {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.ToolButton {
            icon.name: root.onlyFavorites ? "emblem-favorite" : "emblem-favorite-symbolic"
            icon.color: root.onlyFavorites ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            text: "Favorites"
            checkable: true
            checked: root.onlyFavorites
            onClicked: { root.onlyFavorites = !root.onlyFavorites; root.revision++; }
        }
        Controls.ToolButton {
            icon.name: root.onlyPicks ? "starred-symbolic" : "non-starred-symbolic"
            text: "Picks"
            checkable: true
            checked: root.onlyPicks
            onClicked: { root.onlyPicks = !root.onlyPicks; root.revision++; }
        }
        Controls.ToolButton {
            icon.name: "media-record"
            text: "Live"
            checkable: true
            checked: root.onlyLive
            onClicked: { root.onlyLive = !root.onlyLive; root.revision++; }
        }
    }
    Repeater {
        model: root.columns
        delegate: ColumnLayout {
            id: colItem
            required property var modelData
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: colItem.modelData.title; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: colItem.modelData.values
                    delegate: Kirigami.Chip {
                        required property var modelData
                        readonly property string mode: root.modeOf(colItem.modelData.id, modelData.id)
                        text: (mode === "in" ? "+ " : mode === "out" ? "- " : "") + modelData.text + " (" + modelData.tracks.length + ")"
                        closable: false
                        checkable: true
                        checked: mode !== ""
                        onClicked: root.cycle(colItem.modelData.id, modelData.id)
                    }
                }
            }
        }
    }
    // What the Focus hides, and the way back.
    ColumnLayout {
        visible: root.active && root.hiddenCount > 0
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            visible: root.withNames.length > 0
            wrapMode: Text.Wrap
            text: (root.shownCount === 1 ? "1 track with " : root.shownCount + " tracks with ") + root.withNames.join(", ")
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.withoutNames.length > 0
            wrapMode: Text.Wrap
            text: (root.hiddenCount === 1 ? "1 track without " : root.hiddenCount + " tracks without ") + root.withoutNames.join(", ")
        }
        Controls.Button {
            text: "View complete album"
            icon.name: "view-list-details"
            onClicked: root.clear()
        }
    }
}
