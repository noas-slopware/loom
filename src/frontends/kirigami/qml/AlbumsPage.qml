import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's album browser: count line ("25 of 777 albums" when narrowed), Play now, then one toolbar
// (Focus, the favourites heart, the applied Focus values as chips, Create Smart Playlist | sort,
// Filter), the Focus panel under it when open, and the cover grid.
Kirigami.ScrollablePage {
    id: page
    title: "My Albums"

    property var navArgs: ({})
    function reload() {}

    readonly property var view: Roon.albumsView || ({})
    readonly property var applied: view.focus || []
    readonly property bool narrowed: applied.length > 0 || !!view.favorites || !!(view.filter || "").trim()
    property bool focusOpen: false
    onFocusOpenChanged: Roon.watchFocus(focusOpen)
    Component.onDestruction: if (focusOpen) Roon.watchFocus(false)

    // "25 of 777 albums": the whole library's count (Home's stats, or the last unnarrowed total).
    property int libraryTotal: 0
    readonly property int albumsTotal: libraryTotal > 0 ? libraryTotal : ((Roon.home && Roon.home.stats) ? Roon.home.stats.albums : 0) || 0
    Connections {
        target: Roon.albums
        function onTotalChanged() { if (!page.narrowed && Roon.albums.total > 0) page.libraryTotal = Roon.albums.total; }
    }
    Component.onCompleted: if (!narrowed) libraryTotal = Roon.albums.total

    readonly property bool compact: width < Kirigami.Units.gridUnit * 36

    function updateView(delta) {
        const v = Object.assign({}, view);
        for (const k in delta)
            v[k] = delta[k];
        Roon.setAlbumsView(v);
    }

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
    // Duplicates, Hidden, Track count and Disc count have no "leave out" side in Roon's criteria.
    function canExclude(f) {
        if (f.column === "trackcount" || f.column === "disccount")
            return false;
        return !(f.column === "inspector" && (f.id === "duplicates" || f.id === "hidden"));
    }
    function toggleValue(col, val) {
        if (val.kind === "range") {
            const cur = applied.find(x => x.column === val.id);
            moreDialog.openRange(val.id, val.id === "disccount" ? "Disc count" : "Track count",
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

    FocusMoreDialog {
        id: moreDialog
        applied: page.applied
        onValueClicked: (column, value) => page.toggleValue(column, value)
        onRangeChosen: (columnId, id, text, extra) => page.applyRange(columnId, id, text, extra)
    }

    Timer {
        id: filterTimer
        interval: 300
        onTriggered: page.updateView({ filter: filterField.text })
    }

    // Screenshot hooks (Main passes the page's key as navArgs.shot): "focus", "apply_<col>_<id>",
    // "more_<col>", "range", "sort", "date", "filter_<text>".
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: {
            const parts = String(page.navArgs.shot).split("_");
            if (["focus", "apply", "more", "range"].indexOf(parts[0]) >= 0)
                page.focusOpen = true;
            if (parts[0] === "apply") {
                const c = Roon.focusColumns.find(x => x.id === parts[1]);
                const v = c ? (c.values || []).find(x => x.id === parts[2]) || c.values[0] : null;
                if (c && v) page.toggleValue(c, v);
            } else if (parts[0] === "more") {
                const c = Roon.focusColumns.find(x => x.id === parts[1]);
                if (c) { moreDialog.column = c; moreDialog.open(); }
            } else if (parts[0] === "range") {
                const c = Roon.focusColumns.find(x => x.id === "inspector2");
                const v = c ? (c.all || c.values || []).find(x => x.kind === "range") : null;
                page.focusOpen = true;
                if (c && v) page.toggleValue(c, v);
            } else if (parts[0] === "filter") {
                page.updateView({ filter: parts[1] || "" });
            } else if (parts[0] === "sort") {
                grid.headerItem.sortButton.openMenu();
            } else if (parts[0] === "date") {
                const c = Roon.focusColumns.find(x => x.id === "added");
                page.focusOpen = true;
                if (c) { moreDialog.column = c; moreDialog.open(); }
            }
        }
    }

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property real target: Roon.prefs.allowMoreCovers ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 11
        readonly property int columns: Math.max(2, Math.floor(width / target))
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth - gap + Kirigami.Units.gridUnit * 4.3
        model: Roon.albums
        boundsBehavior: Flickable.StopAtBounds

        // The header changes height (Focus panel, chips); GridView would hold the first cover still
        // and push the header up. Keep the top in view unless the user scrolled away.
        property bool atTop: true
        onMovementEnded: atTop = atYBeginning
        Connections {
            target: grid.headerItem
            function onHeightChanged() { if (grid.atTop) Qt.callLater(() => grid.positionViewAtBeginning()); }
        }
        Connections {
            target: page
            function onFocusOpenChanged() { grid.atTop = true; Qt.callLater(() => grid.positionViewAtBeginning()); }
        }

        header: Item {
            property alias sortButton: sortButton
            width: grid.width
            height: headCol.implicitHeight + Kirigami.Units.largeSpacing
            ColumnLayout {
                id: headCol
                x: Kirigami.Units.smallSpacing
                width: parent.width - Kirigami.Units.smallSpacing * 2
                spacing: Kirigami.Units.smallSpacing

                Controls.Label {
                    Layout.fillWidth: true
                    text: page.narrowed && page.albumsTotal > 0
                          ? Roon.albums.total.toLocaleString(Qt.locale(), "f", 0) + " of " + page.albumsTotal.toLocaleString(Qt.locale(), "f", 0) + " albums"
                          : Roon.albums.total.toLocaleString(Qt.locale(), "f", 0) + " albums"
                    color: Kirigami.Theme.disabledTextColor
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: page.compact ? 1 : 2
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.smallSpacing

                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        PlaySplitButton {
                            kind: "album"
                            onPlay: how => Roon.playAlbumsView(how)
                        }
                        Controls.ToolButton {
                            icon.name: page.focusOpen ? "arrow-down" : "arrow-right"
                            text: "Focus"
                            display: Controls.AbstractButton.TextBesideIcon
                            checkable: true
                            checked: page.focusOpen
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: "Focus (Ctrl+G)"
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: page.focusOpen = !page.focusOpen
                            Shortcut { sequence: "Ctrl+G"; enabled: page.visible; onActivated: page.focusOpen = !page.focusOpen }
                        }
                        Controls.ToolButton {
                            icon.name: page.view.favorites ? "emblem-favorite" : "emblem-favorite-symbolic"
                            icon.color: page.view.favorites ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                            text: "Favorites only"
                            display: Controls.AbstractButton.IconOnly
                            checkable: true
                            checked: !!page.view.favorites
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: page.updateView({ favorites: !page.view.favorites })
                        }
                        Repeater {
                            model: page.applied
                            delegate: FocusChip {
                                required property var modelData
                                required property int index
                                text: modelData.text || ""
                                exclude: !!modelData.exclude
                                canExclude: page.canExclude(modelData)
                                onToggled: {
                                    const f = page.applied.slice();
                                    f[index] = Object.assign({}, f[index], { exclude: !f[index].exclude });
                                    page.updateView({ focus: f });
                                }
                                onRemoved: {
                                    const f = page.applied.slice();
                                    f.splice(index, 1);
                                    page.updateView({ focus: f });
                                }
                            }
                        }
                        Controls.ToolButton {
                            visible: page.applied.length > 0
                            icon.name: "media-playlist-append"
                            text: "Create Smart Playlist"
                            onClicked: root.openCreateSmartPlaylist(page.applied)
                        }
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignTop | (page.compact ? Qt.AlignLeft : Qt.AlignRight)
                        Layout.fillWidth: page.compact
                        spacing: Kirigami.Units.smallSpacing
                        SortButton {
                            id: sortButton
                            page: "albums"
                        }
                        Kirigami.SearchField {
                            id: filterField
                            Layout.fillWidth: page.compact
                            Layout.preferredWidth: page.compact ? -1 : Kirigami.Units.gridUnit * 12
                            placeholderText: "Filter"
                            text: page.view.filter || ""
                            onTextEdited: filterTimer.restart()
                        }
                    }
                }

                FocusPanel {
                    id: panel
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    visible: page.focusOpen
                    columns: Roon.focusColumns
                    applied: page.applied
                    modes: page.view.modes || ({})
                    onValueClicked: (column, value) => page.toggleValue(column, value)
                    onMoreClicked: column => { moreDialog.column = column; moreDialog.open(); }
                    onModeChosen: (column, mode) => {
                        const m = Object.assign({}, page.view.modes || {});
                        m[column] = mode;
                        page.updateView({ modes: m });
                    }
                }
            }
        }

        delegate: Item {
            id: cell
            required property var model
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                imageKey: cell.model.image || ""
                title: cell.model.title || ""
                subtitle: cell.model.artist || ""
                detail: cell.model.format || ""
                compilation: !!cell.model.compilation
                playable: true
                menuKind: "album"
                menuOid: cell.model.oid || ""
                menuKey: cell.model.key
                onClicked: root.openAlbum(cell.model.key)
                onPlayClicked: Roon.playAlbum(cell.model.key, "now")
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: grid.count === 0 && !Roon.albums.loading && page.narrowed
            text: "No albums match"
            explanation: "Take a Focus value off, or change the filter."
            icon.name: "view-filter"
        }
    }
}
