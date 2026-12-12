import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's table browsers (My Tracks, My Compositions, History; survey N5b, N5c): no sort dropdown, the column
// headers sort. The active header is in the accent colour with ▲/▼ (clicking it flips the
// direction, another header starts in its own; "#" doesn't sort), the gear chooses the columns
// (with Restore defaults), a drag handle on each header edge resizes the column (remembered), a search glyph in the
// filterable headers opens that column's text filter (Roon never sets the global filter on Tracks and Compositions),
// a row plays (tracks) or opens (compositions), ⋯ is the item menu.
// On a phone the table is two-line rows and the headers become one Sort menu.
// columns: [{ id, role, title, sort ("" = not sortable), width (gridUnits) | flex, art, tnum, link, people (a row field
//   of [{key, name}] drawn as links), format ("time" | "ago"), filter (the browserView `columns` key), fixed (can't be
//   hidden), off (hidden until chosen) }]
// Above the rows (scrolling with them): BrowserBar, the play split, Focus and heart of Tracks / Compositions (filterable pages).
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    function reload() {}

    property string listName: "tracks"       // Roon.library(listName)
    property string sortPage: "tracks"
    property string noun: "tracks"
    property string singular: "track"
    property string menuKind: "track"        // the ⋯ menu's kind
    property string placeholderIcon: "audio-x-generic"
    property string emptyText: "Nothing here yet."
    property var columns: []
    property string menuContext: "tracks"    // the track menu's context (History has none)
    property string sectionRole: ""          // a row role to group rows under headings
    property string pageTitle: ""
    // Roon's multi-select: a right click or a long press ticks the row, a tap then ticks more, and the
    // selection bar takes over the top bar. selectRole is the row field the selection is keyed by.
    property bool filterable: false          // the page-wide Filter that narrows the list in the Core (History only)
    property bool columnFilters: false       // the per-column filters of the Tracks and Compositions headers
    property bool browserTools: true         // play split / Focus / heart above the rows (not on History)
    property int totalAll: 0                 // the library's whole count, for "N of M tracks"
    readonly property var bviews: Roon.browserViews || ({})
    readonly property var bview: bviews[sortPage] || ({})
    readonly property var colFilters: bview.columns || ({})
    readonly property bool classical: !!bview.classical
    function setView(delta) {
        const v = Object.assign({}, bview);
        for (const k in delta)
            v[k] = delta[k];
        Roon.setBrowserView(sortPage, v);
    }
    function setFilter(t) { setView({ filter: t }); }
    function setColumnFilter(key, t) {
        const c = Object.assign({}, colFilters);
        c[key] = t;
        setView({ columns: c });
    }
    function openFocus() { if (list.headerItem && list.headerItem.bar) list.headerItem.bar.focusOpen = true; }
    // Page keys (Main.qml): "/" opens the History filter (Tracks and Compositions: the first column filter), Ctrl+A / Ctrl+D.
    function activateFilter() {
        if (filterable) {
            histFilterOpen = true;
            Qt.callLater(() => { tableFilter.forceActiveFocus(); tableFilter.selectAll(); });
        } else if (columnFilters) {
            const first = columns.find(c => !!c.filter);
            if (first)
                Qt.callLater(() => openColumnFilter(first, filterGlyphs[first.id] || null));
        }
    }
    function selectAll() { selState.selectAll(); }
    function selectNone() { selState.end(); }
    readonly property bool selectionActive: selState.active
    property bool histFilterOpen: false
    property var filterGlyphs: ({})
    // Roon's selection bar (My Tracks, My Compositions, History): the Select button or Ctrl+click ticks rows, the top bar turns
    // into the bar loomd describes; right click and long press keep opening the item menu. selectRole is the row field a
    // selection is keyed by (History: the play, whose track is what Play and ⋯ act on).
    property bool libraryBar: true
    property string selectRole: "oid"
    SelectionState { id: selState; page: pg.sortPage }
    function rowKey(r) { return String(r && r[selectRole] !== undefined ? r[selectRole] : ""); }
    function tickRow(i) {
        const r = rows.get(i);
        selState.toggle(rowKey(r), i, r ? r.oid : "");
    }
    // Screenshot hooks ("history@shotEditor", "tracks@shotBar@1"): the bar with n rows ticked; the History editor.
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) tickRow(i + 1); }
    function shotSelect() { shotBar(2); }
    function shotEditor() { shotBar(2); Qt.callLater(() => root.openHistoryEditor(selState.args(), 2, null)); }
    function shotAll() { selState.active = true; selState.selectAll(); tickRow(1); }
    function shotMerge() { shotBar(3); Qt.callLater(() => Router.window.openMerge("work", selState.args())); }
    function shotMenu() { shotBar(2); Qt.callLater(() => selBar.openMenu(null)); }
    function shotJump() { jump.shotType("KA"); }
    function shotFilter() { const c = columns.find(x => !!x.filter); if (c) Qt.callLater(() => openColumnFilter(c, filterGlyphs[c.id] || null)); }
    function shotFilterText() { setColumnFilter("title", "Love"); Qt.callLater(shotFilter); }

    readonly property var rows: Roon.library(listName)
    readonly property var sort: Roon.sorts[sortPage] || ({})
    readonly property var sortOptions: Roon.sortOptions(sortPage)
    readonly property bool compact: width < Kirigami.Units.gridUnit * 42

    Settings {
        id: store
        category: "table-" + pg.sortPage
        property string hidden: "[]"
        property string extra: "[]"
        property string sizes: "{}"          // column id -> width in grid units, set by the header drag handles
    }
    readonly property var hiddenIds: { try { return JSON.parse(store.hidden || "[]"); } catch (e) { return []; } }
    readonly property var extraIds: { try { return JSON.parse(store.extra || "[]"); } catch (e) { return []; } }
    readonly property var sizeMap: { try { return JSON.parse(store.sizes || "{}"); } catch (e) { return ({}); } }
    // Columns shown by default are taken away by the gear menu; the optional ones (off) are added by it.
    function columnOn(c) { return c.fixed || (c.off ? extraIds.indexOf(c.id) >= 0 : hiddenIds.indexOf(c.id) < 0); }
    readonly property var shown: columns.filter(columnOn)
    function toggleColumn(c) {
        const optional = !!c.off;
        const h = (optional ? extraIds : hiddenIds).slice();
        const i = h.indexOf(c.id);
        if (i >= 0)
            h.splice(i, 1);
        else
            h.push(c.id);
        if (optional)
            store.extra = JSON.stringify(h);
        else
            store.hidden = JSON.stringify(h);
    }
    function setColumnWidth(id, units) {
        const m = Object.assign({}, sizeMap);
        m[id] = Math.max(3, Math.round(units * 10) / 10);
        store.sizes = JSON.stringify(m);
    }

    // Fixed columns keep their width, the rest share what is left by flex; a column the user resized is fixed at that width.
    // The playing row's text: the highlight pulled toward the text colour, readable on any scheme.
    readonly property color accent: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.35)
    readonly property real rowPad: Kirigami.Units.largeSpacing
    readonly property real moreWidth: Kirigami.Units.gridUnit * 2.4
    function fixedUnits(c) { return sizeMap[c.id] > 0 ? sizeMap[c.id] : (c.width || 0); }
    function widths(total) {
        const sp = Kirigami.Units.largeSpacing;
        const gaps = sp * shown.length;     // between columns, and before ⋯
        let fixed = 0, flex = 0;
        for (const c of shown) {
            if (fixedUnits(c) > 0) fixed += fixedUnits(c) * Kirigami.Units.gridUnit;
            else flex += c.flex || 1;
        }
        const room = Math.max(0, total - rowPad * 2 - fixed - gaps - moreWidth);
        return shown.map(c => fixedUnits(c) > 0 ? fixedUnits(c) * Kirigami.Units.gridUnit : room * (c.flex || 1) / Math.max(0.01, flex));
    }
    // The page's own scroll bar is off: the list carries the section scroll bar (SectionScrollBar), which takes barW of its right edge.
    verticalScrollBarPolicy: Controls.ScrollBar.AlwaysOff
    readonly property real barW: Kirigami.Settings.isMobile ? 0 : tableBar.implicitWidth
    readonly property var colW: widths(list.width - barW)

    readonly property bool narrowedNow: !!bview.favorites || (bview.focus || []).length > 0 || (bview.filter || "").trim() !== ""
        || Object.keys(colFilters).some(k => String(colFilters[k] || "").trim() !== "")
    readonly property string emptyHint: !!bview.favorites && (bview.focus || []).length > 0 ? "Try turning off favorites, or remove some focus criteria."
        : !!bview.favorites ? "Try turning off favorites."
        : (bview.focus || []).length > 0 ? "Try removing some focus criteria." : ""
    function narrowedTitle() {
        const t = (bview.filter || "").trim();
        return t !== "" ? "No " + noun + " match \"" + t + "\"" : "No " + noun + " match";
    }
    function count() { return rows ? rows.total : 0; }
    function num(n) { return Number(n).toLocaleString(Qt.locale(), "f", 0); }
    // "N tracks", narrowed "N of M tracks"; History: "1 play" / "N plays".
    readonly property string countText: {
        const n = rows ? rows.total : 0;
        if (n <= 0)
            return rows && rows.loading ? "Loading…" : "";
        if (n === 1)
            return "1 " + singular;
        if (narrowedNow && totalAll > n)
            return num(n) + " of " + num(totalAll) + " " + noun;
        return num(n) + " " + noun;
    }

    // Relative play times (History): "Just now", "N minutes ago", ... "N days ago", then a date.
    property real nowMs: Date.now()
    Timer { interval: 30000; running: pg.isCurrentPage; repeat: true; onTriggered: pg.nowMs = Date.now() }
    function agoText(iso) {
        if (!iso)
            return "";
        const t = new Date(iso);
        if (isNaN(t.getTime()))
            return "";
        const secs = Math.max(0, (pg.nowMs - t.getTime()) / 1000);
        const plural = (n, w) => n + " " + w + (n === 1 ? "" : "s") + " ago";
        if (secs < 60) return "Just now";
        if (secs < 3600) return plural(Math.floor(secs / 60), "minute");
        if (secs < 86400) return plural(Math.floor(secs / 3600), "hour");
        if (secs < 86400 * 7) return plural(Math.floor(secs / 86400), "day");
        return t.getFullYear() === new Date(pg.nowMs).getFullYear() ? Qt.formatDate(t, "MMM d") : Qt.formatDate(t, "MMM d, yyyy");
    }

    function activate(r) {
        if (menuKind === "track") {
            if (r.oid) Roon.trackAction(r.oid, "now");
        } else if (r.key) {
            root.openWork(r.key);
        }
    }
    function openMenu(r) {
        if (!r.oid)
            return;
        root.openContextMenu(menuKind, r.oid, menuKind === "track"
            ? { context: menuContext, title: r.title, subtitle: r.subtitle, image: r.image }
            : { context: "grid", title: r.title, subtitle: r.subtitle, image: r.image });
    }
    function openColumnFilter(col, anchor) {
        colFilter.colKey = col.filter;
        colFilter.colTitle = col.title;
        colFilter.anchorItem = anchor;
        colFilter.open();
    }

    // Screenshot hook (Main passes the page's key as navArgs.shot): "gear" opens the column chooser, "sort" the phone sort menu.
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: {
            if (pg.navArgs.shot === "gear") gear.clicked();
            else if (pg.navArgs.shot === "sort") compactSort.clicked();
            else if (pg.navArgs.shot === "colchooser") gearMenu.popup(gear, gear.width - gearMenu.implicitWidth, gear.height);
            else if (pg.navArgs.shot === "colfilter") pg.shotFilterText();
            else if (pg.navArgs.shot === "jump") pg.shotJump();
            else if (list.headerItem && list.headerItem.bar) list.headerItem.bar.shot(String(pg.navArgs.shot));
        }
    }

    title: pageTitle !== "" ? pageTitle : (sortPage === "tracks" ? "My Tracks"
        : sortPage === "works" ? (classical ? "My Classical Compositions" : "My Compositions") : "My History")

    // Where a track's file is: the storage location whose path it starts with (or the only enabled one) and the path under it.
    // The row's `location` (the storage id) and `relativePath` name it exactly; without them the path prefix decides.
    function locationOf(path, locId, relPath) {
        const p = String(path || "");
        const locs = Roon.storage.locations || [];
        let hit = null;
        if (locId)
            hit = locs.find(l => String(l.id) === String(locId)) || null;
        for (const l of hit ? [] : locs)
            if (l.path && p.startsWith(l.path) && (!hit || l.path.length > hit.path.length))
                hit = l;
        if (hit && relPath)
            return { name: hit.name || "", relative: String(relPath) };
        if (!hit) {
            const on = locs.filter(l => !!l.isEnabled);
            if (on.length === 1)
                hit = on[0];
        }
        const rel = hit && hit.path && p.startsWith(hit.path) ? p.substring(hit.path.length).replace(/^[\/\\]+/, "") : p;
        return { name: hit ? hit.name || "" : "", relative: rel };
    }
    // Roon's popup_skipped_path_location: the track's "Storage location" and "Path to file" (the row's location link opens it).
    SheetPopup {
        id: pathPop
        property string filePath: ""
        property string locId: ""
        property string relPath: ""
        readonly property var where: pg.locationOf(filePath, locId, relPath)
        function openFor(anchor, path, locId, relPath) {
            filePath = path;
            pathPop.locId = locId || "";
            pathPop.relPath = relPath || "";
            parent = anchor;
            y = anchor.height + Kirigami.Units.smallSpacing;
            open();
        }
        padding: Kirigami.Units.largeSpacing
        closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
        contentItem: ColumnLayout {
            implicitWidth: Kirigami.Units.gridUnit * 22
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { visible: pathPop.where.name !== ""; text: "Storage location"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Controls.Label { visible: pathPop.where.name !== ""; Layout.fillWidth: true; text: pathPop.where.name; wrapMode: Text.Wrap }
            Controls.Label { text: "Path to file"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Controls.Label { Layout.fillWidth: true; text: pathPop.where.relative; wrapMode: Text.WrapAnywhere }
        }
    }
    // Screenshot hook: the events of a double click on row 3 (click, double click, click), the synthetic tap has no double click.
    function shotDouble() { dblTimer.start(); }
    Timer { id: dblTimer; interval: 800; onTriggered: { const it = list.itemAtIndex(2); if (it) { it.clicked(); it.doubleClicked(); it.clicked(); } } }
    function shotPath() { const c = columns.find(x => x.id === "path"); if (c) store.extra = JSON.stringify([c.id]); }

    // Roon's per-column filter popup (popup_spreadsheet_filter): an input with "Filter", applied after a short delay, Enter or Esc closes.
    Controls.Popup {
        id: colFilter
        property string colKey: ""
        property string colTitle: ""
        property Item anchorItem: null
        parent: anchorItem ? anchorItem : Controls.Overlay.overlay
        y: anchorItem ? anchorItem.height + Kirigami.Units.smallSpacing : 0
        padding: Kirigami.Units.smallSpacing
        closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
        onAboutToShow: { colText.text = pg.colFilters[colKey] || ""; }
        onOpened: colText.forceActiveFocus()
        contentItem: Kirigami.SearchField {
            id: colText
            implicitWidth: Kirigami.Units.gridUnit * 14
            placeholderText: "Filter"
            Accessible.name: "Filter " + colFilter.colTitle
            // accepted is Enter (and the clear button) only: SearchField's autoAccept fires it a moment after every change,
            // so the first letter closed the popup and the rest of the typing went to the list.
            autoAccept: false
            onTextEdited: colTimer.restart()
            onAccepted: { colTimer.stop(); pg.setColumnFilter(colFilter.colKey, text.trim()); colFilter.close(); }
        }
        Timer { id: colTimer; interval: 350; onTriggered: pg.setColumnFilter(colFilter.colKey, colText.text.trim()) }
    }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: ColumnLayout {
            spacing: 0
            SelectionBar {
                id: selBar
                Layout.fillWidth: true
                visible: selState.active
                sel: selState
                surface: pg.sortPage
                kind: pg.menuKind
                menuContext: pg.menuKind === "track" ? pg.menuContext : "grid"
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !selState.active
                Controls.Label {
                    Layout.leftMargin: Kirigami.Units.smallSpacing
                    Layout.fillWidth: pg.compact
                    text: pg.countText
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                }
                // "Show all compositions" / "Show Only classical compositions" (workbrowser_classical_toggle; the capital O is Roon's).
                // On a phone it sits on its own line under the toolbar so Select and Sort keep their room.
                Controls.Label { visible: pg.sortPage === "works" && !pg.compact; text: "·"; color: Kirigami.Theme.disabledTextColor }
                Kirigami.LinkButton {
                    visible: pg.sortPage === "works" && !pg.compact
                    text: pg.classical ? "Show all compositions" : "Show Only classical compositions"
                    onClicked: pg.setView({ classical: !pg.classical })
                }
                Item { Layout.fillWidth: true; visible: !pg.compact }
                Controls.ToolButton {
                    visible: pg.libraryBar
                    icon.name: "edit-select-all"
                    text: "Select"
                    display: pg.compact ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                    onClicked: selState.active = true
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Select " + pg.noun + " (or Ctrl+click)"
                }
                // History: the page-wide Filter link, as Roon's browsers have it ("/" opens it, Esc clears and closes it).
                Kirigami.LinkButton {
                    visible: pg.filterable && !pg.histFilterOpen
                    text: (pg.bview.filter || "").trim() !== "" ? (pg.bview.filter || "").trim() : "Filter"
                    font.weight: (pg.bview.filter || "").trim() !== "" ? Font.Bold : Font.Normal
                    onClicked: pg.activateFilter()
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Filter (/)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                Kirigami.SearchField {
                    id: tableFilter
                    visible: pg.filterable && pg.histFilterOpen
                    Layout.preferredWidth: Kirigami.Units.gridUnit * (pg.compact ? 9 : 14)
                    placeholderText: "Filter"
                    text: pg.bview.filter || ""
                    autoAccept: false   // Enter applies now, typing waits for the timer (see colText)
                    onTextEdited: tableFilterTimer.restart()
                    onAccepted: { tableFilterTimer.stop(); pg.setFilter(text.trim()); }
                    Keys.onEscapePressed: { text = ""; pg.setFilter(""); pg.histFilterOpen = false; }
                    onActiveFocusChanged: if (!activeFocus && text.trim() === "") pg.histFilterOpen = false
                }
                Timer {
                    id: tableFilterTimer
                    interval: 350
                    onTriggered: pg.setFilter(tableFilter.text.trim())
                }
                Controls.ToolButton {
                    id: compactSort
                    visible: pg.compact && pg.columns.some(c => c.sort !== "")
                    icon.name: "view-sort"
                    text: "Sort"
                    onClicked: compactMenu.popup(compactSort, 0, compactSort.height)
                    SheetMenu {
                        id: compactMenu
                        Repeater {
                            model: pg.columns.filter(c => c.sort !== "")
                            delegate: Controls.MenuItem {
                                required property var modelData
                                text: modelData.title
                                checkable: true
                                checked: pg.sort.key === modelData.sort
                                icon.name: checked ? (pg.sort.asc ? "view-sort-ascending" : "view-sort-descending") : ""
                                onTriggered: Roon.chooseSort(pg.sortPage, modelData.sort)
                            }
                        }
                    }
                }
                Controls.ToolButton {
                    id: gear
                    visible: !pg.compact && pg.sortPage !== "history"
                    icon.name: "configure"
                    text: "Choose columns"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: gearMenu.popup(gear, gear.width - gearMenu.implicitWidth, gear.height)
                    SheetMenu {
                        id: gearMenu
                        Repeater {
                            model: pg.columns
                            delegate: Controls.MenuItem {
                                required property var modelData
                                text: modelData.menuTitle || modelData.title
                                checkable: true
                                checked: pg.columnOn(modelData)
                                // The column the list is sorted by can't be taken away.
                                enabled: !modelData.fixed && pg.sort.key !== modelData.sort
                                onTriggered: pg.toggleColumn(modelData)
                            }
                        }
                        Controls.MenuSeparator {}
                        Controls.MenuItem { text: "Restore defaults"; icon.name: "edit-undo"; onTriggered: { store.hidden = "[]"; store.extra = "[]"; store.sizes = "{}"; } }
                    }
                }
            }
            Kirigami.LinkButton {
                Layout.leftMargin: Kirigami.Units.smallSpacing
                visible: pg.sortPage === "works" && pg.compact && !selState.active
                text: pg.classical ? "Show all compositions" : "Show Only classical compositions"
                onClicked: pg.setView({ classical: !pg.classical })
            }
            // Column headers: sort by clicking, the glyph filters the column, the edge drags it wider or narrower.
            Item {
                visible: !pg.compact
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 2
                Row {
                    x: pg.rowPad - Kirigami.Units.smallSpacing * 2   // the sort button pads its text by one smallSpacing: header text and cell text start on the same x
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Kirigami.Units.largeSpacing
                    Repeater {
                        model: pg.shown
                        delegate: Item {
                            id: head
                            required property var modelData
                            required property int index
                            readonly property bool active: modelData.sort !== "" && pg.sort.key === modelData.sort
                            readonly property bool filtered: !!modelData.filter && String(pg.colFilters[modelData.filter] || "").trim() !== ""
                            width: pg.colW[index] || 0
                            height: Kirigami.Units.gridUnit * 1.8
                            Component.onCompleted: if (modelData.filter) { const g = Object.assign({}, pg.filterGlyphs); g[modelData.id] = head; pg.filterGlyphs = g; }
                            RowLayout {
                                anchors.fill: parent
                                anchors.rightMargin: Kirigami.Units.smallSpacing
                                spacing: 0
                                Controls.AbstractButton {
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: implicitWidth
                                    enabled: head.modelData.sort !== ""
                                    hoverEnabled: true
                                    padding: Kirigami.Units.smallSpacing
                                    text: head.modelData.title
                                    onClicked: Roon.chooseSort(pg.sortPage, head.modelData.sort)
                                    Accessible.role: Accessible.Button
                                    background: Rectangle {
                                        radius: Kirigami.Units.cornerRadius
                                        color: parent.hovered && parent.enabled ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08) : "transparent"
                                    }
                                    contentItem: RowLayout {
                                        spacing: Kirigami.Units.smallSpacing
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: head.modelData.title
                                            elide: Text.ElideRight
                                            font.pointSize: Ui.smallFont.pointSize
                                            font.weight: Font.Bold
                                            color: head.active ? pg.accent : Kirigami.Theme.disabledTextColor
                                        }
                                        Kirigami.Icon {
                                            visible: head.active
                                            source: pg.sort.asc ? "arrow-up" : "arrow-down"
                                            color: pg.accent
                                            isMask: true
                                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                            Layout.preferredHeight: Layout.preferredWidth
                                        }
                                    }
                                }
                                Controls.ToolButton {
                                    visible: pg.columnFilters && !!head.modelData.filter
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.smallSpacing
                                    Layout.preferredHeight: Layout.preferredWidth
                                    icon.name: "search"
                                    icon.width: Kirigami.Units.iconSizes.small
                                    icon.height: Kirigami.Units.iconSizes.small
                                    icon.color: head.filtered ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                                    text: "Filter " + head.modelData.title
                                    display: Controls.AbstractButton.IconOnly
                                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                    Controls.ToolTip.text: text
                                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    onClicked: pg.openColumnFilter(head.modelData, head)
                                }
                                Item { Layout.fillWidth: true }
                            }
                            // The drag handle on the header's edge (matter_spreadsheet_header_drag_handle).
                            Item {
                                id: grip
                                anchors.right: parent.right
                                anchors.rightMargin: -Kirigami.Units.largeSpacing / 2 - width / 2
                                width: Kirigami.Units.smallSpacing * 3
                                height: parent.height
                                property real startW: 0
                                HoverHandler { id: gripHover; cursorShape: Qt.SplitHCursor }
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: gripDrag.active || gripHover.hovered ? 2 : 1
                                    height: parent.height * 0.55
                                    color: gripDrag.active ? Kirigami.Theme.highlightColor : Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, gripHover.hovered ? 0.4 : 0.15)
                                }
                                DragHandler {
                                    id: gripDrag
                                    target: null
                                    yAxis.enabled: false
                                    cursorShape: Qt.SplitHCursor
                                    onActiveChanged: if (active) grip.startW = head.width
                                    onTranslationChanged: if (active) pg.setColumnWidth(head.modelData.id, (grip.startW + translation.x) / Kirigami.Units.gridUnit)
                                }
                            }
                        }
                    }
                }
                Kirigami.Separator { anchors.bottom: parent.bottom; width: parent.width }
            }
        }
    }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
        // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
        onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
        clip: true
        model: pg.rows
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        focus: true
        Component.onCompleted: forceActiveFocus()
        Keys.onPressed: ev => ev.accepted = jump.handleKey(ev)
        Controls.ScrollBar.vertical: SectionScrollBar { id: tableBar; page: pg.sortPage; view: list }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: list.forceActiveFocus() }
        JumpPanel { id: jump; page: pg.sortPage; view: list }
        // The header grows with the Focus panel; a ListView keeps the first row where it was and pushes the header
        // up out of view. Keep the top in view unless the user has scrolled away.
        property bool atTop: true
        onMovementEnded: atTop = atYBeginning
        Connections {
            target: list.headerItem
            function onHeightChanged() { if (list.atTop) Qt.callLater(() => list.positionViewAtBeginning()); }
        }
        header: Loader {
            width: ListView.view ? ListView.view.width : 0
            active: pg.browserTools
            visible: active
            readonly property var bar: item ? item.bar : null
            sourceComponent: Item {
                readonly property alias bar: toolsBar
                width: parent ? parent.width : 0
                // largeSpacing above and below: the bar sat right on the column header's rule (1 px).
                height: toolsBar.implicitHeight + Kirigami.Units.largeSpacing * 2
                BrowserBar {
                    id: toolsBar
                    x: pg.rowPad
                    y: Kirigami.Units.largeSpacing
                    width: parent.width - pg.rowPad * 2 - pg.barW
                    page: pg.sortPage
                    editSmart: pg.navArgs && pg.navArgs.editSmart ? pg.navArgs.editSmart : ({})
                    showFilter: false
                    showSort: false
                }
            }
        }
        section.property: pg.sectionRole
        section.criteria: ViewSection.FullString
        section.delegate: Kirigami.ListSectionHeader {
            required property string section
            width: ListView.view ? ListView.view.width : 0
            label: section
        }
        delegate: Controls.ItemDelegate {
            id: row
            required property int index
            required property var model
            // The whole row: loomd sends more fields than the model's roles (marks, people, played time).
            readonly property var rd: { void row.model.title; void row.model.oid; return pg.rows.get(row.index) || ({}); }
            readonly property bool nowPlaying: !!model.trackKey && model.trackKey === Roon.nowPlayingInfo.trackKey
            width: ListView.view.width
            leftPadding: pg.rowPad
            rightPadding: pg.rowPad + pg.barW
            topPadding: Kirigami.Units.smallSpacing
            bottomPadding: Kirigami.Units.smallSpacing
            highlighted: selState.active && selState.isPicked(pg.rowKey(row.model))
            onPressed: hold.consumed = false
            // Roon's track rows (LB-58): a click selects (browser.select_toggle), a double click plays. Compositions open on a click.
            property bool wasActive: false
            property bool dbl: false
            onClicked: {
                if (hold.consumed)
                    return;
                if (dbl) {
                    dbl = false;
                    return;
                }
                if (pg.menuKind === "track" && pg.libraryBar) {
                    wasActive = selState.active;
                    pg.tickRow(index);
                } else if (selState.active) {
                    pg.tickRow(index);
                } else {
                    pg.activate(pg.rows.get(index));
                }
            }
            onDoubleClicked: {
                if (hold.consumed || pg.menuKind !== "track" || !pg.libraryBar)
                    return;
                // The first click ticked the row: put the selection back as it was, then play.
                dbl = true;
                pg.tickRow(index);
                if (!wasActive && !selState.has)
                    selState.end();
                pg.activate(pg.rows.get(index));
            }
            // Ctrl+click ticks the row (and starts selecting), as in any file list.
            TapHandler {
                enabled: pg.libraryBar
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; pg.tickRow(row.index); }
            }
            ContextTrigger {
                id: hold
                menuKind: pg.menuKind
                menuOid: row.model.oid || ""
                menuHint: pg.menuKind === "track"
                    ? { context: pg.menuContext, title: row.model.title, subtitle: row.model.subtitle, image: row.model.image }
                    : { context: "grid", title: row.model.title, subtitle: row.model.subtitle, image: row.model.image }
            }

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                // Wide: one cell per column.
                Repeater {
                    model: pg.compact ? [] : pg.shown
                    delegate: Item {
                        id: cell
                        required property var modelData
                        required property int index
                        Layout.preferredWidth: pg.colW[index] || 0
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.8
                        readonly property bool hasPeople: !cell.modelData.art && !!cell.modelData.people && (row.rd[cell.modelData.people] || []).length > 0
                        // Each cell makes only the kind it is (Loaders): with all three made and two hidden, a page of
                        // tracks held 4,500 items, and every one of them is walked when the page slides in or out (Kirigami
                        // turns a page's `enabled` off and on as it leaves and enters the view; Back to it took a second).
                        // The title cell: cover, then the title with Roon's red tags and the in-row marks.
                        Loader {
                            anchors.fill: parent
                            active: !!cell.modelData.art
                            sourceComponent: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Item {
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                                    Layout.preferredHeight: Layout.preferredWidth
                                    CoverImage {
                                        anchors.fill: parent
                                        imageKey: row.model.image || ""
                                        requestSize: 120
                                        fallbackIcon: pg.placeholderIcon
                                    }
                                    Rectangle {
                                        anchors.fill: parent
                                        visible: row.nowPlaying
                                        radius: Kirigami.Units.cornerRadius
                                        color: Qt.rgba(0, 0, 0, 0.55)
                                        NowPlayingBars { anchors.centerIn: parent; color: "white" }
                                    }
                                }
                                TrackMarks {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    visible: pg.menuKind === "track"
                                    title: row.model[cell.modelData.role] || ""
                                    titleColor: row.nowPlaying ? pg.accent : Kirigami.Theme.textColor
                                    rowData: row.rd
                                }
                                Controls.Label {
                                    visible: pg.menuKind !== "track"
                                    Layout.fillWidth: true
                                    text: row.model[cell.modelData.role] || ""
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    color: row.nowPlaying ? pg.accent : Kirigami.Theme.textColor
                                }
                            }
                        }
                        // Artists and composers as links, " / " apart (track_browser_track_artists).
                        Loader {
                            active: cell.hasPeople
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            sourceComponent: LinkLine {
                                links: row.rd[cell.modelData.people] || []
                                kind: cell.modelData.people === "composers" ? "composer" : "artist"
                                separator: " / "
                                secondary: true
                                elide: Text.ElideRight
                                wrapMode: Text.NoWrap
                            }
                        }
                        Loader {
                            active: !cell.modelData.art && !cell.hasPeople
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            sourceComponent: LinkText {
                                text: cell.modelData.format === "time" ? (row.model[cell.modelData.role] > 0 ? Ui.formatTime(row.model[cell.modelData.role]) : "")
                                      : cell.modelData.format === "ago" ? pg.agoText(row.rd.playedAt)
                                      : cell.modelData.format === "rd" ? String(row.rd[cell.modelData.role] === undefined ? "" : row.rd[cell.modelData.role])
                                      : cell.modelData.id === "path" ? pg.locationOf(row.rd.path, row.rd.location, row.rd.relativePath).relative
                                      : (row.model[cell.modelData.role] || "")
                                href: cell.modelData.id === "path" ? (text !== "" ? "x" : "")
                                      : cell.modelData.link && row.model.albumKey ? Router.href("album", row.model.albumKey) : ""
                                routed: cell.modelData.id !== "path"
                                onActivated: if (cell.modelData.id === "path") pathPop.openFor(cell, row.rd.path || "", row.rd.location, row.rd.relativePath)
                                baseColor: Kirigami.Theme.disabledTextColor
                                font.features: cell.modelData.tnum ? { "tnum": 1 } : ({})
                            }
                        }
                    }
                }
                // Phone: cover, title over "artist · album", length (made only on a narrow page).
                Loader {
                    active: pg.compact
                    visible: active
                    Layout.fillWidth: true
                    sourceComponent: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Item {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.8
                            Layout.preferredHeight: Layout.preferredWidth
                            CoverImage {
                                anchors.fill: parent
                                imageKey: row.model.image || ""
                                requestSize: 120
                                fallbackIcon: pg.placeholderIcon
                            }
                            Rectangle {
                                anchors.fill: parent
                                visible: row.nowPlaying
                                radius: Kirigami.Units.cornerRadius
                                color: Qt.rgba(0, 0, 0, 0.55)
                                NowPlayingBars { anchors.centerIn: parent; color: "white" }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            TrackMarks {
                                Layout.fillWidth: true
                                visible: pg.menuKind === "track"
                                title: row.model.title || ""
                                titleColor: row.nowPlaying ? pg.accent : Kirigami.Theme.textColor
                                rowData: row.rd
                            }
                            Controls.Label {
                                visible: pg.menuKind !== "track"
                                Layout.fillWidth: true
                                text: row.model.title || ""
                                elide: Text.ElideRight
                                color: row.nowPlaying ? pg.accent : Kirigami.Theme.textColor
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: [row.model.subtitle, pg.menuKind === "track" ? row.model.albumTitle : row.model.form].filter(s => !!s).join(" · ")
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                        Controls.Label {
                            visible: pg.menuKind === "track" && !!row.model.trailing
                            text: pg.sortPage === "history" ? pg.agoText(row.rd.playedAt) : (row.model.trailing || "")
                            color: Kirigami.Theme.disabledTextColor
                            font.features: { "tnum": 1 }
                        }
                    }
                }
                Controls.ToolButton {
                    Layout.preferredWidth: pg.moreWidth
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    enabled: !!row.model.oid
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: pg.openMenu(pg.rows.get(row.index))
                }
            }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            visible: list.count === 0 && !!pg.rows && pg.rows.loading
            running: visible
        }
        LibraryEmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !!pg.rows && !pg.rows.loading
            noun: pg.noun
            narrowed: pg.narrowedNow
            narrowedTitle: pg.narrowedTitle()
            narrowedHint: pg.emptyHint
            iconName: pg.placeholderIcon
            emptyText: pg.sortPage === "history" ? pg.emptyText : ""
        }
    }
}
