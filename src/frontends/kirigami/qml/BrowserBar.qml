import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's browser toolbar, one component for every library browser (survey N4): Play now split
// (plays everything in view), Focus (opens the panel), the favourites heart, the applied Focus values
// as chips, Create Smart Playlist | Sort, Filter, and the Focus panel under it. `page` is albums
// (the older albumsView calls) or tracks, artists, composers, works (Compositions), history, genres
// (browserViews). History and Genres have the filter only; History also has no play call.
// Everything that changes the view goes through updateView(): the Core re-runs that page's query
// and answers with the view prop, so a sort click never drops what is applied here.
ColumnLayout {
    id: bar
    property string page: "albums"
    property string sortPage: page          // Roon.sortOptions key (the Composers page sorts as composers)
    property bool showFilter: true          // false on the table pages: they keep Filter in their own header
    property bool showSort: true
    property bool focusOpen: false

    readonly property bool isAlbums: page === "albums"
    readonly property bool canPlay: ["albums", "tracks", "artists", "composers", "works"].indexOf(page) >= 0
    readonly property bool canFocus: ["history", "genres"].indexOf(page) < 0
    readonly property bool canSmart: page === "albums" || page === "tracks"
    readonly property var bviews: Roon.browserViews || ({})
    readonly property var view: isAlbums ? (Roon.albumsView || ({})) : (bviews[page] || ({}))
    readonly property var applied: view.focus || []
    readonly property bool narrowed: applied.length > 0 || !!view.favorites || !!(view.filter || "").trim()
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36
    // Roon's empty-result hints for what is narrowing the list.
    readonly property string emptyHint: !!view.favorites && applied.length > 0 ? "Try turning off favorites, or remove some focus criteria."
        : !!view.favorites ? "Try turning off favorites."
        : applied.length > 0 ? "Try removing some focus criteria."
        : (view.filter || "").trim() !== "" ? "Try a different filter." : ""
    readonly property alias sortButton: sortButton

    // One Focus panel is watched at a time: only while this page is on screen and its panel open.
    readonly property bool watching: focusOpen && canFocus && visible
    onWatchingChanged: {
        if (isAlbums)
            Roon.watchFocus(watching);
        else
            Roon.watchFocusFor(page, watching);
    }
    Component.onDestruction: if (watching) { if (isAlbums) Roon.watchFocus(false); else Roon.watchFocusFor(page, false); }

    spacing: Kirigami.Units.smallSpacing

    function updateView(delta) {
        const v = Object.assign({}, view);
        for (const k in delta)
            v[k] = delta[k];
        if (isAlbums)
            Roon.setAlbumsView(v);
        else
            Roon.setBrowserView(page, v);
    }
    function setFilter(text) { updateView({ filter: text }); }

    // Columns that hold one value (decade, most played, played/added in the last, star rating) swap it.
    function singleCol(colId, valId) {
        return ["decade", "mostplayed", "played", "added"].indexOf(colId) >= 0 || (colId === "rating" && valId !== "picks");
    }
    function chipText(colId, val) {
        if (colId === "mostplayed") return val.id + " Most played";
        if (colId === "played") return val.id === "7300" ? "Played" : "Played in the last " + String(val.text || "").toLowerCase();
        if (colId === "added") return "Added in the last " + String(val.text || "").toLowerCase();
        return val.text || "";
    }
    // Duplicates, Hidden, Track count and Disc count have no "leave out" side in Roon's criteria; neither do the ranges.
    function canExclude(f) {
        if (["trackcount", "disccount", "albumcount", "reccount"].indexOf(f.column) >= 0)
            return false;
        return !(f.column === "inspector" && (f.id === "duplicates" || f.id === "hidden"));
    }
    function toggleValue(col, val) {
        if (val.kind === "range") {
            const cur = applied.find(x => x.column === val.id);
            showRange(val.id, String(val.text || col.title || "").replace(/…$/, ""),
                                 val.rangeMin || 1, val.rangeMax || 50, cur ? (cur.min || 0) : 0, cur ? (cur.max || 0) : 0);
            return;
        }
        const f = applied.slice();
        const at = f.findIndex(x => x.column === col.id && x.id === val.id);
        if (at >= 0) {
            f.splice(at, 1);
        } else {
            if (singleCol(col.id, val.id))
                for (let i = f.length - 1; i >= 0; i--)
                    if (f[i].column === col.id && singleCol(f[i].column, f[i].id))
                        f.splice(i, 1);
            f.push({ column: col.id, id: val.id, text: chipText(col.id, val), exclude: false });
        }
        updateView({ focus: f });
    }
    function applyRange(colId, id, text, extra) {
        const f = applied.filter(x => x.column !== colId);
        f.push(Object.assign({ column: colId, id: id, text: text, exclude: false }, extra || {}));
        updateView({ focus: f });
    }
    // Screenshot hooks: "focus", "apply_<col>_<id>", "more_<col>", "range", "sort", "date", "filter_<text>", "heart".
    function shot(spec) {
        const parts = String(spec).split("_");
        if (["focus", "apply", "more", "range", "date"].indexOf(parts[0]) >= 0)
            focusOpen = true;
        if (parts[0] !== "focus" && Roon.focusColumns.length === 0 && parts[0] !== "filter" && parts[0] !== "heart") {
            shotAgain.spec = spec;       // the panel's columns are still on their way
            shotAgain.restart();
            return;
        }
        const cols = Roon.focusColumns;
        if (parts[0] === "apply") {
            const c = cols.find(x => x.id === parts[1]);
            const v = c ? (c.values || []).find(x => x.id === parts[2]) || c.values[0] : null;
            if (c && v) toggleValue(c, v);
        } else if (parts[0] === "more") {
            const c = cols.find(x => x.id === parts[1]);
            if (c) showMore(c);
        } else if (parts[0] === "range") {
            for (const c of cols) {
                const v = (c.all || c.values || []).find(x => x.kind === "range");
                if (v) { toggleValue(c, v); break; }
            }
        } else if (parts[0] === "filter") {
            setFilter(parts[1] || "");
        } else if (parts[0] === "heart") {
            updateView({ favorites: true });
        } else if (parts[0] === "sort") {
            sortButton.openMenu();
        } else if (parts[0] === "date") {
            const c = cols.find(x => x.id === "added");
            if (c) showMore(c);
        }
    }

    // The View more / range dialog is built the first time one is asked for.
    Loader {
        id: moreLoader
        active: false
        sourceComponent: FocusMoreDialog {
            applied: bar.applied
            onValueClicked: (column, value) => bar.toggleValue(column, value)
            onRangeChosen: (columnId, id, text, extra) => bar.applyRange(columnId, id, text, extra)
        }
    }
    function showMore(column) {
        moreLoader.active = true;
        moreLoader.item.column = column;
        moreLoader.item.open();
    }
    function showRange(colId, title, lo, hi, curLo, curHi) {
        moreLoader.active = true;
        moreLoader.item.openRange(colId, title, lo, hi, curLo, curHi);
    }
    Timer {
        id: shotAgain
        property string spec
        interval: 600
        onTriggered: bar.shot(spec)
    }
    Timer {
        id: filterTimer
        interval: 300
        onTriggered: bar.setFilter(filterField.text)
    }

    GridLayout {
        Layout.fillWidth: true
        columns: bar.compact ? 1 : 2
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: Kirigami.Units.smallSpacing

        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            PlaySplitButton {
                visible: bar.canPlay
                kind: "album"
                onPlay: how => bar.isAlbums ? Roon.playAlbumsView(how) : Roon.playBrowserView(bar.page, how)
            }
            Controls.ToolButton {
                visible: bar.canFocus
                icon.name: bar.focusOpen ? "arrow-down" : "arrow-right"
                text: "Focus"
                display: Controls.AbstractButton.TextBesideIcon
                checkable: true
                checked: bar.focusOpen
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: "Focus (Ctrl+G)"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: bar.focusOpen = !bar.focusOpen
                Shortcut { sequence: "Ctrl+G"; enabled: bar.visible && bar.canFocus; onActivated: bar.focusOpen = !bar.focusOpen }
            }
            Controls.ToolButton {
                visible: bar.canFocus
                icon.name: bar.view.favorites ? "emblem-favorite" : "emblem-favorite-symbolic"
                icon.color: bar.view.favorites ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                text: "Favorites only"
                display: Controls.AbstractButton.IconOnly
                checkable: true
                checked: !!bar.view.favorites
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: bar.updateView({ favorites: !bar.view.favorites })
            }
            Repeater {
                model: bar.applied
                delegate: FocusChip {
                    required property var modelData
                    required property int index
                    text: modelData.text || ""
                    exclude: !!modelData.exclude
                    canExclude: bar.canExclude(modelData)
                    onToggled: {
                        const f = bar.applied.slice();
                        f[index] = Object.assign({}, f[index], { exclude: !f[index].exclude });
                        bar.updateView({ focus: f });
                    }
                    onRemoved: {
                        const f = bar.applied.slice();
                        f.splice(index, 1);
                        bar.updateView({ focus: f });
                    }
                }
            }
            Controls.ToolButton {
                visible: bar.canSmart && bar.applied.length > 0
                icon.name: "media-playlist-append"
                text: "Create Smart Playlist"
                onClicked: root.openCreateSmartPlaylist(bar.applied, bar.page)
            }
        }

        RowLayout {
            visible: bar.showSort || bar.showFilter
            Layout.alignment: Qt.AlignTop | (bar.compact ? Qt.AlignLeft : Qt.AlignRight)
            Layout.fillWidth: bar.compact
            spacing: Kirigami.Units.smallSpacing
            SortButton {
                id: sortButton
                visible: bar.showSort && options.length > 0
                page: bar.sortPage
            }
            Kirigami.SearchField {
                id: filterField
                visible: bar.showFilter
                Layout.fillWidth: bar.compact
                Layout.preferredWidth: bar.compact ? -1 : Kirigami.Units.gridUnit * 12
                placeholderText: "Filter"
                text: bar.view.filter || ""
                onTextEdited: filterTimer.restart()
            }
        }
    }

    // Built when opened and dropped when closed (its columns are a few hundred items).
    Loader {
        id: panelLoader
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.smallSpacing
        active: bar.focusOpen
        visible: active
        sourceComponent: FocusPanel {
            columns: Roon.focusPage === bar.page ? Roon.focusColumns : []
            applied: bar.applied
            modes: bar.view.modes || ({})
            onValueClicked: (column, value) => bar.toggleValue(column, value)
            onMoreClicked: column => bar.showMore(column)
            onModeChosen: (column, mode) => {
                const m = Object.assign({}, bar.view.modes || {});
                m[column] = mode;
                bar.updateView({ modes: m });
            }
        }
    }
}
