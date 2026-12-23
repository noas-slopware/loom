import QtQuick
import QtQuick.Controls.Basic
import Loom

// The toolbar every library browser shares with My Albums (docs: Browser views): Play now split, then one row of XS pills
// (Focus, the heart, the applied Focus values, Create Smart Playlist | page tools, Filter) with the Focus panel under it.
// `page` is tracks | artists | composers | works | history | genres; the view lives in Roon.browserViews[page] and every
// change sends the whole merged view (setBrowserView replaces it). History and Genres only have the text filter, the
// Tracks and Compositions text filters are per column (TablePage's header search icons) and arrive in view.columns.
Column {
    id: root
    property string page
    property bool hasFocus: true
    property bool hasHeart: true
    property bool hasFilter: true
    property bool hasPlay: true
    property bool hasSmart: false
    property string noun: "items"
    // Page tools that sit left of Filter (the page's sort).
    property Component tools: null
    // Width the toolbar lays out in (the page gives its own margins).
    property real barWidth: width
    readonly property var view: Roon.browserViews[page] || ({})
    readonly property var applied: view.focus || []
    readonly property bool narrowed: applied.length > 0 || !!view.favorites || !!(view.filter || "").trim()
    property bool filtering: false
    property bool focusOpen: false
    // A page's "/" and Ctrl+G.
    function focusFilter() { if (hasFilter) { filtering = true; filterInput.forceActiveFocus(); } }
    function toggleFocus() { if (hasFocus) focusOpen = !focusOpen; }
    onFocusOpenChanged: Roon.watchFocusFor(page, focusOpen)
    Component.onDestruction: if (focusOpen) Roon.watchFocusFor(page, false)
    // The view with a change merged in: a text filter or the heart alone must not drop the Focus values.
    function change(delta) {
        const v = Object.assign({}, root.view);
        for (const k in delta)
            v[k] = delta[k];
        Roon.setBrowserView(root.page, v);
    }
    function single(column, id) {
        return ["decade", "mostplayed", "played", "added", "compositiondate"].indexOf(column) >= 0 || (column === "rating" && id !== "picks");
    }
    function chipText(column, value) {
        switch (column) {
        case "mostplayed": return value.id + " Most played";
        case "played": return value.id === "7300" ? "Played" : "Played in the last " + value.text.toLowerCase();
        case "added": return "Added in the last " + value.text.toLowerCase();
        default: return value.text;
        }
    }
    readonly property var columnNames: ({ title: "Title", album: "Album", albumArtist: "Album artist", artist: "Artist", composer: "Composer", path: "Path",
                                          period: "Period", form: "Form", instrumentation: "Instrumentation" })
    readonly property var rangeNames: ({ albumcount: "Album count", performancecount: "Recording count", trackcount: "Track count", disccount: "Disc count" })
    function toggleValue(column, value) {
        if (value.kind === "range") {
            const cur = root.applied.find(x => x.column === value.id);
            moreDialog.openRange(value.id, root.rangeNames[value.id] || String(value.text).replace("…", ""),
                                 value.rangeMin || 1, value.rangeMax || 50, cur ? (cur.min || 0) : 0, cur ? (cur.max || 0) : 0);
            return;
        }
        const f = root.applied.slice();
        const at = f.findIndex(x => x.column === column.id && x.id === value.id);
        if (at >= 0) {
            f.splice(at, 1);
        } else {
            if (single(column.id, value.id))
                for (let i = f.length - 1; i >= 0; i--)
                    if (f[i].column === column.id && single(f[i].column, f[i].id))
                        f.splice(i, 1);
            f.push({ column: column.id, id: value.id, text: chipText(column.id, value), exclude: false });
        }
        change({ focus: f });
    }
    function applyRange(columnId, id, text, extra) {
        const f = root.applied.filter(x => x.column !== columnId);
        f.push(Object.assign({ column: columnId, id: id, text: text, exclude: false }, extra || {}));
        change({ focus: f });
    }
    // Duplicates, Hidden and the counts have no "leave out" side in Roon's criteria.
    function canExclude(f) {
        if (["trackcount", "disccount", "albumcount", "performancecount"].indexOf(f.column) >= 0) return false;
        return !((f.column === "inspector") && (f.id === "duplicates" || f.id === "hidden"));
    }

    spacing: Ui.spacingL
    DSplitButton {
        visible: root.hasPlay
        text: "Play now"
        iconName: "play_arrow"
        onClicked: Roon.playBrowserView(root.page, "now")
        onMenuTriggered: a => Roon.playBrowserView(root.page, a)
        menuItems: [
            { text: "Shuffle", icon: "shuffle", action: "shuffle" },
            { text: "Add next", icon: "playlist_play", action: "next" },
            { text: "Queue", icon: "queue_music", action: "queue" },
            { text: "Start radio", icon: "radio", action: "radio" }
        ]
    }
    // Phone widths: the page's tools go under the chips and the filter field gets a row of its own.
    readonly property bool narrow: barWidth < 700
    Item {
        id: toolbar
        width: root.barWidth
        visible: root.hasFocus || root.hasHeart || root.hasFilter || root.tools !== null
        height: root.narrow ? chips.height + Ui.spacingS + tools.height + (root.filtering ? Ui.spacingS + Ui.buttonHeightXS : 0)
                            : Math.max(Ui.buttonHeightXS, chips.height)
        Flow {
            id: chips
            anchors.left: parent.left
            anchors.right: root.narrow ? parent.right : tools.left
            anchors.rightMargin: root.narrow ? 0 : Ui.spacingL
            anchors.top: root.narrow ? parent.top : undefined
            anchors.verticalCenter: root.narrow ? undefined : parent.verticalCenter
            spacing: Ui.spacingS
            DButton {
                visible: root.hasFocus
                variant: root.focusOpen ? "filled" : "tonal"
                text: "Focus"
                iconName: root.focusOpen ? "expand_more" : "chevron_right"
                buttonHeight: Ui.buttonHeightXS
                // Roon's small screens: Focus opens the page's mini-focus dialog.
                onClicked: root.narrow ? miniFocus.open() : root.focusOpen = !root.focusOpen
            }
            DButton {
                visible: root.hasHeart
                variant: root.view.favorites ? "filled" : "tonal"
                iconName: "favorite"
                buttonHeight: Ui.buttonHeightXS
                Accessible.name: "Favorites"
                onClicked: root.change({ favorites: !root.view.favorites })
            }
            // The Tracks and Compositions per-column text filters (set from the table's header icons, or by "View tracks in library").
            Repeater {
                model: Object.keys(root.view.columns || {})
                delegate: DChip {
                    required property string modelData
                    selected: true
                    removable: true
                    text: (root.columnNames[modelData] || modelData) + ": " + root.view.columns[modelData]
                    onRemoved: {
                        const c = Object.assign({}, root.view.columns);
                        delete c[modelData];
                        root.change({ columns: c });
                    }
                }
            }
            Repeater {
                model: root.hasFocus ? root.applied : []
                delegate: FocusChip {
                    required property var modelData
                    required property int index
                    text: modelData.text
                    exclude: !!modelData.exclude
                    canExclude: root.canExclude(modelData)
                    onToggled: {
                        const f = root.applied.slice();
                        f[index] = Object.assign({}, f[index], { exclude: !f[index].exclude });
                        root.change({ focus: f });
                    }
                    onRemoved: {
                        const f = root.applied.slice();
                        f.splice(index, 1);
                        root.change({ focus: f });
                    }
                }
            }
            DButton {
                visible: root.hasSmart && Roon.features.smartPlaylists && root.applied.length > 0
                variant: "text"
                text: "Create Smart Playlist"
                iconName: "playlist_add"
                buttonHeight: Ui.buttonHeightXS
                onClicked: smartDialog.open()
            }
                DButton {
                    visible: !!Window.window.editingSmart && Window.window.editingSmart.page === root.page
                    variant: "filled"
                    text: "Update smart playlist"
                    iconName: "save"
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: {
                        Roon.muse("updateSmartPlaylist", { oid: Window.window.editingSmart.oid, page: root.page });
                        Window.window.editingSmart = null;
                    }
                }
        }
        // A Flow: on a narrow screen the tools wrap onto a second line instead of running past the edge.
        Flow {
            id: tools
            Binding on width { when: root.narrow; value: toolbar.width }
            anchors.right: root.narrow ? undefined : parent.right
            anchors.left: root.narrow ? parent.left : undefined
            anchors.top: root.narrow ? chips.bottom : parent.top
            anchors.topMargin: root.narrow ? Ui.spacingS : 0
            spacing: Ui.spacingS
            Rectangle {
                id: filterBox
                parent: root.narrow ? toolbar : tools
                x: 0
                y: root.narrow ? chips.height + Ui.spacingS + tools.height + Ui.spacingS : 0
                visible: root.filtering
                onVisibleChanged: if (visible) filterInput.forceActiveFocus()
                width: root.narrow ? toolbar.width : 220
                height: Ui.buttonHeightXS
                radius: height / 2
                color: Theme.surfaceContainerHighest
                TextInput {
                    id: filterInput
                    anchors.fill: parent
                    anchors.leftMargin: Ui.spacingM
                    anchors.rightMargin: Ui.spacingM
                    verticalAlignment: TextInput.AlignVCenter
                    font.family: Theme.fontFamily
                    font.pixelSize: Ui.fontSizeMedium
                    color: Theme.onSurface
                    clip: true
                    text: root.view.filter || ""
                    onTextEdited: filterDelay.restart()
                    Keys.onEscapePressed: { text = ""; root.filtering = false; root.change({ filter: "" }); }
                }
                Timer { id: filterDelay; interval: 300; onTriggered: root.change({ filter: filterInput.text }) }
            }
            Loader { sourceComponent: root.tools; active: root.tools !== null }
            DButton {
                visible: root.hasFilter
                variant: root.filtering ? "filled" : "tonal"
                text: "Filter"
                iconName: "search"
                buttonHeight: Ui.buttonHeightXS
                onClicked: {
                    root.filtering = !root.filtering;
                    if (root.filtering)
                        filterInput.forceActiveFocus();
                    else {
                        filterInput.text = "";
                        root.change({ filter: "" });
                    }
                }
            }
        }
    }
    AlbumFocusPanel {
        id: panel
        visible: root.hasFocus && root.focusOpen
        width: root.barWidth
        height: visible ? implicitHeight : 0
        columns: Roon.focusPage === root.page ? Roon.focusColumns : []
        applied: root.applied
        modes: root.view.modes || ({})
        onValueClicked: (column, value) => root.toggleValue(column, value)
        onMoreClicked: column => { moreDialog.column = column; moreDialog.open(); }
        onModeChosen: (column, mode) => {
            const m = Object.assign({}, root.view.modes || {});
            m[column] = mode;
            root.change({ modes: m });
        }
    }
    // The empty states Roon words for a narrowed browser (docs: Browser views): the title, then the hint.
    StyledText {
        visible: root.empty && !!root.view.filter
        text: root.noun !== "" ? "No " + root.noun + " match \"" + root.view.filter + "\"" : "No matches for \"" + root.view.filter + "\""
        font.pixelSize: Ui.fontSizeLarge
    }
    StyledText {
        visible: root.narrowed && root.emptyHint !== ""
        text: root.emptyHint
        color: Theme.onSurfaceVariant
    }
    // Set by the page: true when the narrowed view shows nothing.
    property bool empty: false
    readonly property string emptyHint: !root.empty || !root.narrowed ? ""
        : root.view.favorites && root.applied.length > 0 ? "Try turning off favorites, or remove some focus criteria"
        : root.view.favorites ? "Try turning off favorites"
        : root.applied.length > 0 ? "Try removing some focus criteria" : ""

    FocusMoreDialog {
        id: moreDialog
        parent: Overlay.overlay
        applied: root.applied
        onValueClicked: (column, value) => root.toggleValue(column, value)
        onRangeChosen: (columnId, id, text, extra) => root.applyRange(columnId, id, text, extra)
        onCleared: columnId => root.change({ focus: root.applied.filter(x => x.column !== columnId) })
    }
    FocusMiniDialog {
        id: miniFocus
        parent: Overlay.overlay
        page: root.page
        sortable: root.tools !== null
        canSmart: root.hasSmart && Roon.features.smartPlaylists
        columns: Roon.focusPage === root.page ? Roon.focusColumns : []
        applied: root.applied
        modes: root.view.modes || ({})
        onAboutToShow: Roon.watchFocusFor(root.page, true)
        onClosed: if (!root.focusOpen) Roon.watchFocusFor(root.page, false)
        onValueClicked: (column, value) => root.toggleValue(column, value)
        onMoreClicked: column => { moreDialog.column = column; moreDialog.open(); }
        onModeChosen: (column, mode) => { const m = Object.assign({}, root.view.modes || {}); m[column] = mode; root.change({ modes: m }); }
        onSmartRequested: smartDialog.open()
    }
    SmartPlaylistDialog {
        id: smartDialog
        parent: Overlay.overlay
        applied: root.applied
        page: root.page
        noun: root.noun
        onEditFocus: { if (root.narrow) miniFocus.open(); else root.focusOpen = true; }
    }
    // Screenshot hooks (Main.showPage).
    function shotFocus() { root.focusOpen = true; }
    function shotMini() { miniFocus.open(); }
    function shotApply(columnId, valueId) {
        const c = Roon.focusColumns.find(x => x.id === columnId);
        const v = c ? (c.all || c.values).find(x => x.id === valueId) || c.values[0] : null;
        if (c && v) root.toggleValue(c, v);
    }
    function shotMore(columnId) {
        const c = Roon.focusColumns.find(x => x.id === columnId);
        if (c) { moreDialog.column = c; moreDialog.open(); }
    }
    function shotFilter(text) { root.filtering = true; root.change({ filter: text }); }
}
