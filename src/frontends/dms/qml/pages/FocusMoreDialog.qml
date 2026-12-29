import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Focus "View more" ([N4]):
// - list mode (remote or local): every value of one column with counts, search field for remote
//   columns, plus Roon's "Sort by library" / "Sort alphabetically" toggle on Genres.
// - daterange mode ("Added in the last"): custom From / To import date range + quick presets.
// - range mode (Inspector Track count / Disc count): min & max sliders.
DialogFrame {
    id: root
    property var column: ({})
    property var applied: []
    property string genreSort: "library"   // "library" (count desc) | "alpha" (A–Z)
    property int rangeLo: 1
    property int rangeHi: 20
    property string dateFrom: ""
    property string dateTo: ""

    // "years": Roon's menu_focus_year (a histogram of albums per year with two handles); "daterange": menu_focus_added
    // (the import heat map plus a From / To range); "range": the Inspector's number popup; else a list (focus_list).
    readonly property bool hasYears: column.id === "decade" && (column.years || []).length > 1
    readonly property string mode: hasYears ? "years" : column.more === "daterange" ? "daterange"
                                 : column.more === "range" ? "range" : "list"
    readonly property bool remote: column.more === "remote"
    readonly property bool isGenres: column.id === "genres"
    readonly property bool isTags: String(column.id || "").toLowerCase().endsWith("tags")
    readonly property int bitrateMax: bitrateMaxOf(column)
    readonly property int yearMin: yearEdge(column, 0)
    readonly property int yearMax: yearEdge(column, 1)
    readonly property bool hasBitrate: column.id === "samplerate" && bitrateMax > 0
    function bitrateMaxOf(c) { return c && c.bitrate && c.bitrate.max ? c.bitrate.max : 0; }
    function yearEdge(c, last) { const ys = c && c.years ? c.years : []; return ys.length === 0 ? 0 : ys[last ? ys.length - 1 : 0].year; }
    readonly property var otherProfiles: (Roon.profiles || []).filter(p => p.id !== Roon.profileId)
    readonly property string needle: search.text.trim().toLowerCase()
    readonly property var rawRows: remote ? ((Roon.focusMore.column === column.id ? Roon.focusMore.rows : null) || []) : (column.all || column.values || [])
    readonly property var rows: filteredRows(sortedRows(rawRows, column.id, genreSort))
    readonly property bool loading: remote && (Roon.focusMore.column !== column.id || !!Roon.focusMore.loading)
    signal valueClicked(var column, var value)
    signal rangeChosen(string columnId, string id, string text, var extra)
    signal cleared(string columnId)
    // The year dialog's handles, the tags dialog's whose-tags choice and the genre tree's open rows.
    property int yearLo: 0
    property int rateMin: 0
    property int rateMax: 0
    property int yearHi: 0
    property string tagProfile: ""
    property bool sharedTags: false
    property var expanded: ({})            // genre name -> true
    property var tree: ({})                // genre name -> [{name, albums, artists, subgenreCount, expandable}]
    function filteredRows(list) {
        if (remote || needle === "") return list;
        return list.filter(r => String(r.text || "").toLowerCase().indexOf(needle) >= 0);
    }
    // The genres as a tree: each row, then its sub-genres while it is open (focus_genres.expand_arrow).
    readonly property var flat: {
        const out = [];
        const walk = (items, depth) => {
            for (const r of items) {
                out.push({ row: r, depth: depth, open: !!expanded[r.id] });
                if (expanded[r.id] && tree[r.id])
                    walk(tree[r.id].map(s => ({ id: s.name, text: s.name, count: s.albums, expandable: s.expandable })), depth + 1);
            }
        };
        walk(rows, 0);
        return out;
    }
    // The import heat map's data: counts per "YYYY-MM-DD" and the years that have any.
    readonly property var heatCounts: buildHeat(column.days || [])
    readonly property int heatMax: heatMaxOf(heatCounts)
    readonly property var heatYears: heatYearsOf(heatCounts)
    function buildHeat(days) {
        const o = {};
        for (let i = 0; i < days.length; i++)
            if (days[i].count > 0) o[days[i].date] = days[i].count;
        return o;
    }
    function heatMaxOf(counts) {
        let m = 1;
        const ks = Object.keys(counts);
        for (let i = 0; i < ks.length; i++) m = Math.max(m, counts[ks[i]]);
        return m;
    }
    function heatYearsOf(counts) {
        const y = {};
        const ks = Object.keys(counts);
        for (let i = 0; i < ks.length; i++) y[parseInt(ks[i])] = true;
        return Object.keys(y).map(Number).sort();
    }
    // The date a heat map cell stands for (null outside the year): the year's weeks start on Sunday.
    function heatDate(y, wk, wd, first) {
        const doy = wk * 7 + wd - first;
        const d = new Date(y, 0, 1 + doy);
        if (doy < 0 || d.getFullYear() !== y) return null;
        return y + "-" + String(d.getMonth() + 1).padStart(2, "0") + "-" + String(d.getDate()).padStart(2, "0");
    }
    function topOf(bars) {
        let m = 1;
        for (let i = 0; i < bars.length; i++) m = Math.max(m, bars[i].count);
        return m;
    }
    function toggleOpen(r) {
        const e = Object.assign({}, expanded);
        e[r.id] = !e[r.id];
        expanded = e;
        if (e[r.id] && !tree[r.id])
            Roon.muse("genreTree", { name: r.id });
    }
    Connections {
        target: Roon
        function onGenreTreeChanged() {
            const g = Object.assign({}, Roon.genreTree);
            if (g.name && g.subgenres) {
                const t = Object.assign({}, root.tree);
                t[g.name] = g.subgenres;
                root.tree = t;
            }
        }
    }
    function reload(text) {
        if (isTags)
            Roon.muse("focusMore", { column: column.id, filter: text, tagProfile: tagProfile, sharedTags: sharedTags });
        else
            Roon.loadFocusMore(column.id, text);
    }

    function sortedRows(list, colId, sortBy) {
        if (!list || list.length === 0) return [];
        if (colId !== "genres" || sortBy !== "alpha") return list;
        const copy = [];
        for (let i = 0; i < list.length; i++) copy.push(list[i]);
        copy.sort((a, b) => {
            const cmp = String(a.text || "").localeCompare(String(b.text || ""));
            return cmp !== 0 ? cmp : ((b.count || 0) - (a.count || 0));
        });
        return copy;
    }

    function openRange(colId, title, minVal, maxVal, curMin, curMax) {
        column = { id: colId, title: title, more: "range", rangeMin: minVal, rangeMax: maxVal };
        rangeLo = curMin > 0 ? Math.max(minVal, Math.min(maxVal, curMin)) : minVal;
        rangeHi = curMax > 0 ? Math.max(rangeLo, Math.min(maxVal, curMax)) : maxVal;
        open();
    }

    function isoOffset(daysAgo) {
        const d = new Date(Date.now() - daysAgo * 86400000);
        const y = d.getFullYear();
        const m = String(d.getMonth() + 1).padStart(2, "0");
        const day = String(d.getDate()).padStart(2, "0");
        return y + "-" + m + "-" + day;
    }

    dialogWidth: 540
    height: Math.min(parent ? parent.height - 48 : 700,
                     mode === "list" ? 640
                     : mode === "years" ? 500
                     : mode === "daterange" ? ((column.days || []).length > 0 ? 640 : 376) : 320)
    onAboutToShow: {
        search.text = "";
        expanded = ({});
        tagProfile = "";
        sharedTags = false;
        if (hasBitrate) {
            const b = root.applied.find(f => f.column === "bitrate");
            rateMin = b && b.min > 0 ? b.min : 0;
            rateMax = b && b.max > 0 ? b.max : 0;
        }
        if (mode === "years") {
            const d = root.applied.find(f => f.column === "decade" && f.max > 0);
            yearLo = d ? Math.max(yearMin, Math.min(yearMax, d.min)) : yearMin;
            yearHi = d ? Math.max(yearLo, Math.min(yearMax, d.max)) : yearMax;
        } else if (mode === "daterange") {
            const existing = root.applied.find(f => f.column === "added" && String(f.id).indexOf("..") >= 0);
            if (existing) {
                const parts = String(existing.id).split("..");
                dateFrom = parts[0] || root.column.minDate || isoOffset(365);
                dateTo = parts[1] || root.column.maxDate || isoOffset(0);
            } else {
                dateFrom = root.column.minDate || isoOffset(365);
                dateTo = root.column.maxDate || isoOffset(0);
            }
            fromInput.text = dateFrom;
            toInput.text = dateTo;
        } else if (remote) {
            Roon.loadFocusMore(column.id, "");
        }
    }
    function isApplied(v) { return root.applied.some(f => f.column === root.column.id && f.id === v.id); }

    contentItem: Item {
        Row {
            id: headRow
            width: parent.width
            spacing: Style.spacingM
            LineText {
                width: root.isGenres && root.mode === "list" ? parent.width - sortBtn.width - parent.spacing : parent.width
                text: root.mode === "years" ? "Year" : root.mode === "daterange" ? "Import date" : root.column.dialogTitle || root.column.title || ""
                font.pixelSize: Style.fontSizeXXLarge
                anchors.verticalCenter: parent.verticalCenter
            }
            LoomButton {
                id: sortBtn
                visible: root.mode === "list" && root.column.id === "genres"
                variant: "tonal"
                buttonHeight: Style.buttonHeightXS
                iconName: "sort"
                text: root.genreSort === "alpha" ? "Sort alphabetically" : "Sort by library"
                anchors.verticalCenter: parent.verticalCenter
                onClicked: {
                    genreSortMenu.items = [
                        { action: "library", text: "Sort by library", checked: root.genreSort === "library" },
                        { action: "alpha", text: "Sort alphabetically", checked: root.genreSort === "alpha" }
                    ];
                    const p = sortBtn.mapToItem(genreSortMenu.parent, 0, sortBtn.height + Style.spacingXS);
                    genreSortMenu.x = Math.max(0, p.x - Math.max(0, genreSortMenu.implicitWidth - sortBtn.width));
                    genreSortMenu.y = p.y;
                    genreSortMenu.open();
                }
            }
        }
        ActionMenu {
            id: genreSortMenu
            onTriggered: action => root.genreSort = action
        }

        // --- List mode (remote or local) ------------------------------------------------
        DSearchField {
            id: search
            height: visible ? implicitHeight : 0
            visible: root.mode === "list"
            anchors.top: headRow.bottom
            anchors.topMargin: Style.spacingL
            width: parent.width
            placeholderText: "Filter"
            onTextEdited: if (root.remote) searchDelay.restart()
            Timer { id: searchDelay; interval: 300; onTriggered: root.reload(search.text.trim()) }
        }
        // Roon's "Focus on tags": whose tags (My Tags, another profile) and "Shared Tags" (the global ones).
        Row {
            id: tagsBar
            visible: root.mode === "list" && root.isTags
            anchors.top: search.bottom
            anchors.topMargin: visible ? Style.spacingM : 0
            width: parent.width
            height: visible ? 48 : 0
            spacing: Style.spacingL
            ChoiceField {
                anchors.verticalCenter: parent.verticalCenter
                fieldWidth: 200
                options: [{ value: "", label: "My Tags" }].concat(root.otherProfiles.map(p => ({ value: p.id, label: p.name })))
                value: root.tagProfile
                onChoose: v => { root.tagProfile = v; root.reload(search.text.trim()); }
            }
            DToggle { anchors.verticalCenter: parent.verticalCenter; checked: root.sharedTags; onToggled: on => { root.sharedTags = on; root.reload(search.text.trim()); } }
            LineText { anchors.verticalCenter: parent.verticalCenter; text: "Shared Tags" }
        }
        // The Sample rate dialog's "Restrict lossy files to bitrate": a minimum and a maximum, each with a clear link.
        Column {
            id: bitrateBox
            visible: root.mode === "list" && root.hasBitrate
            anchors.bottom: buttons.top
            anchors.bottomMargin: visible ? Style.spacingM : 0
            width: parent.width
            height: visible ? implicitHeight : 0
            spacing: Style.spacingXS
            LineText { text: "Restrict lossy files to bitrate"; font.weight: Style.fontWeightMedium }
            Row {
                spacing: Style.spacingM
                Column {
                    spacing: 2
                    NumberField { width: 150; steppers: false; unit: "kbps"; from: 0; to: root.bitrateMax; value: root.rateMin; onCommit: v => root.rateMin = Math.round(v) }
                    LinkText { text: "Clear minimum"; font.pixelSize: Style.fontSizeSmall; onActivated: root.rateMin = 0 }
                }
                LineText { anchors.top: parent.top; anchors.topMargin: 10; text: "-" }
                Column {
                    spacing: 2
                    NumberField { width: 150; steppers: false; unit: "kbps"; from: 0; to: root.bitrateMax; value: root.rateMax; onCommit: v => root.rateMax = Math.round(v) }
                    LinkText { text: "Clear maximum"; font.pixelSize: Style.fontSizeSmall; onActivated: root.rateMax = 0 }
                }
            }
        }
        DListView {
            id: list
            visible: root.mode === "list"
            anchors.top: root.isTags ? tagsBar.bottom : search.bottom
            anchors.topMargin: Style.spacingL
            anchors.bottom: root.hasBitrate ? bitrateBox.top : buttons.top
            anchors.bottomMargin: Style.spacingL
            width: parent.width
            clip: true
            spacing: 2
            model: !visible ? [] : root.isGenres ? root.flat : root.rows.map(r => ({ row: r, depth: 0, open: false }))
            delegate: ListRow {
                id: row
                required property var modelData
                required property int index
                readonly property var r: modelData.row
                readonly property bool applied: root.isApplied(r)
                width: list.width
                height: 56
                first: index === 0
                last: index === list.count - 1
                selected: applied
                enabled: !r.disabled
                onClicked: root.valueClicked(root.column, r)
                // The genre tree's arrow (focus_genres.expand_arrow) asks genreTree {name}.
                LoomIconButton {
                    id: arrow
                    visible: root.isGenres && (row.modelData.depth === 0 || row.r.expandable !== false)
                    x: row.modelData.depth * (Style.spacingXL + Style.spacingS)
                    anchors.verticalCenter: parent.verticalCenter
                    buttonSize: 32; iconSize: Style.iconSizeMedium
                    iconName: row.modelData.open ? "expand_more" : "chevron_right"
                    tooltipText: row.modelData.open ? "Collapse" : "Expand"
                    onClicked: root.toggleOpen(row.r)
                }
                LineText {
                    anchors.left: parent.left
                    anchors.leftMargin: root.isGenres ? row.modelData.depth * (Style.spacingXL + Style.spacingS) + 40 : 0
                    anchors.right: countText.left
                    anchors.rightMargin: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: row.r.text
                    color: row.applied ? Style.primary : Style.onSurface
                    font.weight: row.applied ? Style.fontWeightBold : Style.fontWeight
                }
                LineText {
                    id: countText
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.r.count >= 0
                    text: row.r.count
                    color: Style.onSurfaceVariant
                    font.features: { "tnum": 1 }
                }
            }
        }
        LoadingState { compact: true; anchors.centerIn: list; width: list.width; visible: root.mode === "list" && list.count === 0 && root.loading }
        EmptyState { compact: true; anchors.centerIn: list; width: list.width; visible: root.mode === "list" && list.count === 0 && !root.loading; icon: "search_off"; text: "Nothing matches." }

        // --- Date range mode ("Added in the last" View more) ----------------------------
        Column {
            visible: root.mode === "daterange"
            anchors.top: headRow.bottom
            anchors.topMargin: Style.spacingL
            width: parent.width
            spacing: Style.spacingL
            // Roon's focus_added_chart: one block per day of each year (the library's imports per day), light blue
            // (#AAC0FE) to deep blue (#5456D2) by count, the hovered day named; one button per year picks that year.
            Column {
                id: heat
                visible: root.heatYears.length > 0
                width: parent.width
                spacing: Style.spacingS
                property string hoverText: " "
                LineText { text: heat.hoverText; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                DFlickable {
                    width: parent.width
                    height: Math.min(220, heatCanvas.height)
                    contentWidth: heatCanvas.width
                    contentHeight: heatCanvas.height
                    clip: true
                    Canvas {
                        id: heatCanvas
                        readonly property int cell: 6
                        readonly property int gap: 2
                        readonly property int labelW: 36
                        readonly property int headH: 14
                        readonly property int yearH: 7 * (cell + gap) + 6
                        width: labelW + 53 * (cell + gap)
                        height: headH + root.heatYears.length * yearH
                        Accessible.name: "Albums imported per day"
                        Connections { target: root; function onHeatCountsChanged() { heatCanvas.requestPaint(); } }
                        onPaint: {
                            const ctx = getContext("2d");
                            ctx.reset();
                            ctx.font = "9px sans-serif";
                            ctx.fillStyle = Style.withAlpha(Style.onSurface, 0.7);
                            const months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
                            for (let m = 0; m < 12; m++) ctx.fillText(months[m], labelW + (m * 53 / 12) * (cell + gap), 9);
                            const hy = root.heatYears;
                            for (let r = 0; r < hy.length; r++) {
                                const top = headH + r * yearH;
                                ctx.fillStyle = Style.withAlpha(Style.onSurface, 0.7);
                                ctx.fillText(String(hy[r]), 0, top + 28);
                                const first = new Date(hy[r], 0, 1).getDay();
                                for (let wk = 0; wk < 54; wk++) for (let wd = 0; wd < 7; wd++) {
                                    const d = root.heatDate(hy[r], wk, wd, first);
                                    if (!d) continue;
                                    const n = root.heatCounts[d] || 0;
                                    if (n === 0) ctx.fillStyle = Style.withAlpha(Style.onSurface, 0.08);
                                    else {
                                        const t = Math.log(1 + n) / Math.log(1 + root.heatMax);
                                        ctx.fillStyle = "rgb(" + Math.round(0xAA + (0x54 - 0xAA) * t) + "," + Math.round(0xC0 + (0x56 - 0xC0) * t) + "," + Math.round(0xFE + (0xD2 - 0xFE) * t) + ")";
                                    }
                                    ctx.fillRect(labelW + wk * (cell + gap), top + wd * (cell + gap), cell, cell);
                                }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            onPositionChanged: mouse => {
                                const wk = Math.floor((mouse.x - heatCanvas.labelW) / (heatCanvas.cell + heatCanvas.gap));
                                const row = Math.floor((mouse.y - heatCanvas.headH) / heatCanvas.yearH);
                                const wd = Math.floor(((mouse.y - heatCanvas.headH) % heatCanvas.yearH) / (heatCanvas.cell + heatCanvas.gap));
                                if (wk < 0 || row < 0 || row >= root.heatYears.length || wd > 6) { heat.hoverText = " "; return; }
                                const y = root.heatYears[row];
                                const d = root.heatDate(y, wk, wd, new Date(y, 0, 1).getDay());
                                heat.hoverText = d ? d + ": " + (root.heatCounts[d] || 0) + " added" : " ";
                            }
                            onExited: heat.hoverText = " "
                        }
                    }
                }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    Repeater {
                        model: root.heatYears
                        delegate: LoomChip {
                            required property int modelData
                            text: String(modelData)
                            onClicked: { fromInput.text = modelData + "-01-01"; toInput.text = modelData + "-12-31"; }
                        }
                    }
                }
            }
            LineText {
                width: parent.width
                text: "Filter albums imported between two dates (YYYY-MM-DD)."
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            Row {
                width: parent.width
                spacing: Style.spacingM
                Column {
                    width: (parent.width - parent.spacing) / 2
                    spacing: Style.spacingXS
                    LineText { text: "From"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                    LoomTextField {
                        id: fromInput
                        width: parent.width
                        onTextChanged: root.dateFrom = text.trim()
                    }
                }
                Column {
                    width: (parent.width - parent.spacing) / 2
                    spacing: Style.spacingXS
                    LineText { text: "To"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                    LoomTextField {
                        id: toInput
                        width: parent.width
                        onTextChanged: root.dateTo = text.trim()
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: [
                        { label: "Last 30 days", days: 30 },
                        { label: "Last 6 months", days: 182 },
                        { label: "This year", days: -1 },
                        { label: "All time", days: 0 }
                    ]
                    delegate: LoomChip {
                        required property var modelData
                        text: modelData.label
                        onClicked: {
                            const today = root.isoOffset(0);
                            if (modelData.days === 0) {
                                fromInput.text = root.column.minDate || root.isoOffset(3650);
                                toInput.text = root.column.maxDate || today;
                            } else if (modelData.days === -1) {
                                fromInput.text = new Date().getFullYear() + "-01-01";
                                toInput.text = today;
                            } else {
                                fromInput.text = root.isoOffset(modelData.days);
                                toInput.text = today;
                            }
                        }
                    }
                }
            }
        }

        // --- Year dialog (menu_focus_year, LB-16): histogram, two handles, steppers ------------------
        Column {
            visible: root.mode === "years"
            anchors.top: headRow.bottom
            anchors.topMargin: Style.spacingL
            width: parent.width
            spacing: Style.spacingM
            LineText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.yearLo === root.yearHi ? String(root.yearLo) : root.yearLo + " – " + root.yearHi
                font.pixelSize: Style.fontSizeXLarge
                font.weight: Style.fontWeightMedium
                color: Style.primary
            }
            Canvas {
                id: histogram
                width: parent.width
                height: 140
                Accessible.name: "Albums per release year"
                readonly property var bars: root.hasYears ? root.column.years : []
                readonly property int topCount: root.topOf(bars)
                // Library counts in grey, the chosen years in the primary colour.
                onPaint: {
                    const ctx = getContext("2d");
                    ctx.reset();
                    if (bars.length === 0) return;
                    const bw = width / bars.length;
                    for (let i = 0; i < bars.length; i++) {
                        const y = bars[i].year;
                        const bh = Math.max(2, (height - 4) * bars[i].count / topCount);
                        ctx.fillStyle = y >= root.yearLo && y <= root.yearHi ? Style.primary : Style.withAlpha(Style.onSurface, 0.22);
                        ctx.fillRect(i * bw + Math.min(1, bw / 4), height - bh, Math.max(1, bw - 2 * Math.min(1, bw / 4)), bh);
                    }
                }
                Connections { target: root; function onYearLoChanged() { histogram.requestPaint(); } function onYearHiChanged() { histogram.requestPaint(); } }
                onWidthChanged: requestPaint()
                // A click moves the nearer handle there; Roon's handles drag the same way.
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    function moveTo(x) {
                        const bars = histogram.bars;
                        if (bars.length === 0) return;
                        const yr = bars[Math.max(0, Math.min(bars.length - 1, Math.floor(x / (width / bars.length))))].year;
                        if (Math.abs(yr - root.yearLo) <= Math.abs(yr - root.yearHi)) root.yearLo = Math.min(yr, root.yearHi);
                        else root.yearHi = Math.max(yr, root.yearLo);
                    }
                    onPressed: mouse => moveTo(mouse.x)
                    onPositionChanged: mouse => { if (pressed) moveTo(mouse.x); }
                }
            }
            Row {
                spacing: Style.spacingL
                Column {
                    spacing: Style.spacingXS
                    LineText { text: "From"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                    NumberField {
                        from: root.yearMin
                        to: root.yearHi
                        value: root.yearLo
                        onCommit: v => root.yearLo = Math.round(v)
                    }
                }
                Column {
                    spacing: Style.spacingXS
                    LineText { text: "To"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                    NumberField {
                        from: root.yearLo
                        to: root.yearMax
                        value: root.yearHi
                        onCommit: v => root.yearHi = Math.round(v)
                    }
                }
            }
        }

        // --- Int range mode (Track count / Disc count sliders) --------------------------
        Column {
            visible: root.mode === "range"
            anchors.top: headRow.bottom
            anchors.topMargin: Style.spacingL
            width: parent.width
            spacing: Style.spacingL
            readonly property int loBound: root.column.rangeMin || 1
            readonly property int hiBound: Math.max(loBound + 1, root.column.rangeMax || 50)
            readonly property string unit: ({ disccount: "discs", albumcount: "albums", performancecount: "recordings" })[root.column.id] || "tracks"
            LineText {
                text: root.rangeLo + " – " + root.rangeHi + " " + parent.unit
                font.pixelSize: Style.fontSizeLarge
                font.weight: Style.fontWeightMedium
                color: Style.primary
            }
            // Roon's number popup (menu_focus_inspector_number): a min input, "-" and a max input; the values clamp to the stat range.
            Row {
                spacing: Style.spacingM
                NumberField {
                    width: 140
                    steppers: false
                    from: parent.parent.loBound; to: parent.parent.hiBound
                    value: root.rangeLo
                    onCommit: v => { root.rangeLo = Math.round(v); if (root.rangeHi < root.rangeLo) root.rangeHi = root.rangeLo; }
                }
                LineText { anchors.verticalCenter: parent.verticalCenter; text: "-" }
                NumberField {
                    width: 140
                    steppers: false
                    from: parent.parent.loBound; to: parent.parent.hiBound
                    value: root.rangeHi
                    onCommit: v => { root.rangeHi = Math.round(v); if (root.rangeLo > root.rangeHi) root.rangeLo = root.rangeHi; }
                }
            }
        }

        Row {
            id: buttons
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            spacing: Style.spacingS
            LoomButton {
                visible: root.mode !== "list"
                variant: "text"
                text: "Cancel"
                onClicked: root.close()
            }
            LoomButton {
                visible: root.mode === "years"
                text: "Done"
                onClicked: {
                    if (root.yearLo <= root.yearMin && root.yearHi >= root.yearMax) root.cleared("decade");
                    else root.rangeChosen("decade", String(root.yearLo), (root.yearLo === root.yearHi ? "Year: " + root.yearLo : "Year: " + root.yearLo + "–" + root.yearHi), { min: root.yearLo, max: root.yearHi });
                    root.close();
                }
            }
            LoomButton {
                visible: root.mode === "daterange"
                text: "Apply"
                enabled: /^\d{4}-\d{2}-\d{2}$/.test(root.dateFrom) && /^\d{4}-\d{2}-\d{2}$/.test(root.dateTo)
                onClicked: {
                    root.rangeChosen("added", root.dateFrom + ".." + root.dateTo, "Added " + root.dateFrom + " to " + root.dateTo, {});
                    root.close();
                }
            }
            LoomButton {
                visible: root.mode === "range"
                text: "Apply"
                onClicked: {
                    const unitName = ({ disccount: "Discs", albumcount: "Albums", performancecount: "Recordings" })[root.column.id] || "Tracks";
                    const label = unitName + ": " + root.rangeLo + "–" + root.rangeHi;
                    root.rangeChosen(root.column.id, root.rangeLo + "-" + root.rangeHi, label, { min: root.rangeLo, max: root.rangeHi });
                    root.close();
                }
            }
            LoomButton {
                visible: root.mode === "list"
                text: "Done"
                onClicked: {
                    if (root.hasBitrate) {
                        const lo = root.rateMin, hi = root.rateMax;
                        const cur = root.applied.find(f => f.column === "bitrate");
                        if (lo > 0 || hi > 0)
                            root.rangeChosen("bitrate", lo + "-" + hi, "Lossy " + (lo > 0 && hi > 0 ? lo + "–" + hi : hi > 0 ? "up to " + hi : lo + "+") + " kbps", { min: lo, max: hi });
                        else if (cur)
                            root.cleared("bitrate");
                    }
                    root.close();
                }
            }
        }
    }
}
