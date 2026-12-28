import QtQuick
import QtQuick.Controls.Basic
import Loom

// One playlist: header ("181 tracks, 12 hours"), Play (split: shuffle / next / queue),
// Improve chip (on editable non-smart playlists) and ⋯, then its tracks.
LibraryListPage {
    id: root
    objectName: "playlistPage"
    function openImproverHook() { improverItems.begin("1003", "Missing track found"); }
    signal trackMenu(string oid, var anchorItem, var hint)
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    signal playlistMenu(string oid, var anchorItem)
    readonly property var info: Roon.playlistInfo
    readonly property var improver: Roon.playlistImprover
    property Item moreButton: null
    // Screenshot hooks.
    function openPlaylistMenu() { if (moreButton) root.itemMenu("playlist", root.info.oid || "", moreButton, { play: false, title: root.info.title }); }
    function openImprove() { improveDialog.open(); }
    rows: Roon.list("playlist")
    // Roon's playlist filter (track / artist / album text) and column chooser, through the list page's hooks.
    property string filterText: ""
    property var columns: ({ artist: true, album: true, length: true })
    rowFilter: filterText === "" ? null : (r => [r.title, r.subtitle, r.detail, r.artist, r.album].join(" ").toLowerCase().indexOf(filterText) >= 0)
    // The spreadsheet columns the rows carry (playlist rows: albumArtist, composer, format, dynamicRange, dateAdded, plays,
    // lastPlayed, path), after Artist / Album / Length.
    readonly property var extraColumns: [
        { key: "albumArtist", text: "Album artist" }, { key: "composer", text: "Composer" }, { key: "format", text: "Format" },
        { key: "dynamicRange", text: "Dynamic range" }, { key: "dateAdded", text: "Date added" }, { key: "plays", text: "Plays" },
        { key: "lastPlayed", text: "Last played" }, { key: "path", text: "Path" }
    ]
    subtitleOf: r => {
        const out = [columns.artist ? r.subtitle || r.artist || "" : "", columns.album ? r.detail || r.album || "" : "", columns.length ? r.trailing || (r.length ? Ui.formatTime(r.length) : "") : ""];
        for (let i = 0; i < extraColumns.length; ++i) {
            const k = extraColumns[i].key;
            if (columns[k] && r[k] !== undefined && r[k] !== "" && r[k] !== null)
                out.push((k === "plays" ? "Plays: " : "") + String(r[k]));
        }
        return out.filter(s => s !== "").join(" · ");
    }
    function shownCount() {
        if (filterText === "") return rows ? rows.count : 0;
        let n = 0;
        for (let i = 0; rows && i < rows.count; i++) if (rowFilter(rows.get(i))) n++;
        return n;
    }
    title: info.title || ""
    noun: "tracks"
    subtitleText: info.subtitle || ""
    showMore: true
    // Selection: the rows are PlaylistItems (`key`); Remove takes those, play and ⋯ take the rows' tracks (`oid`).
    selectRole: "key"; selSurface: "playlist"; selKind: "playlistItem"; selCallKind: "track"; selContext: "playlistItem"
    selCallOidOf: (row, key) => row ? String(row.oid || "") : ""
    reorderable: !!info.editable && !info.smart
    onActivated: row => Roon.playPlaylist("now", row.key)
    onMoved: (fromRow, toRow) => Roon.movePlaylistItem(fromRow.key || "", toRow.key || "")
    // Roon's playlist track ⋯ adds Remove from playlist (the row's key is its PlaylistItem).
    onMoreRequested: (row, item) => root.trackMenu(row.oid, item, { context: "playlistItem", playlistItem: row.key, title: row.title, subtitle: row.subtitle, image: row.image })
    headerExtra: Component {
      Column {
        spacing: Ui.spacingM
        PlaylistHead { width: root.width - Ui.spacingXL * 2 }
        // The toolbar wraps on a phone instead of running off the edge (all its controls are 40 px high).
        Flow {
            width: root.width - Ui.spacingXL * 2
            spacing: Ui.spacingS
            DSplitButton {
                id: play
                // Settings > Play actions, "Playlists and mixes".
                readonly property var spec: Ui.playButton("playlists")
                visible: !spec.empty
                text: spec.text
                iconName: spec.icon
                hasMenu: spec.hasMenu
                menuItems: spec.menu
                onClicked: Roon.playPlaylist(spec.first)
                onMenuTriggered: a => Roon.playPlaylist(a)
            }
            DButton {
                visible: !!root.info.editable && !root.info.smart && Roon.features.playlistTools
                variant: "tonal"
                buttonHeight: Ui.buttonHeightS
                iconName: "auto_fix_high"
                text: (root.improver.total || 0) > 0 ? "Improve (" + root.improver.total + ")" : "Improve"
                onClicked: improveDialog.open()
            }
            DButton {
                variant: root.selecting ? "filled" : "tonal"
                buttonHeight: Ui.buttonHeightS
                iconName: "checklist"
                text: "Select"
                showLabel: !Ui.compact
                tooltip: "Select"
                onClicked: root.sel.toggleMode()
            }
            DTextField {
                toolbar: true
                width: Ui.compact ? 140 : 200   // leaves the line room for Download and "•••" on a phone
                placeholder: "Filter"
                onEdited: root.filterText = text.trim().toLowerCase()
            }
            StyledText {
                visible: root.filterText !== ""
                height: Ui.buttonHeightS
                verticalAlignment: Text.AlignVCenter
                text: root.shownCount() + " of " + (root.rows ? root.rows.count : 0) + " Tracks"
                color: Theme.onSurfaceVariant
            }
            // playlist_spreadsheet_menu: the columns the rows carry, and Restore defaults.
            DIconButton {
                id: colsBtn
                icon: "view_column"
                tooltip: "Columns"
                onClicked: colsMenu.open()
                DMenu {
                    id: colsMenu
                    y: colsBtn.height
                    items: [{ text: "Track name", checked: true, enabled: false, action: "title" },
                            { text: "Artist", checked: !!root.columns.artist, action: "artist" },
                            { text: "Album", checked: !!root.columns.album, action: "album" },
                            { text: "Length", checked: !!root.columns.length, action: "length" }]
                        .concat(root.extraColumns.map(c => ({ text: c.text, checked: !!root.columns[c.key], action: c.key })))
                        .concat([{ separator: true },
                            { text: "Only show duplicates", checked: !!root.info.onlyDuplicates, action: "dups" },
                            { text: "Restore defaults", action: "reset" }])
                    onTriggered: a => {
                        if (a === "reset") { root.columns = { artist: true, album: true, length: true }; if (root.info.onlyDuplicates) Roon.muse("openPlaylist", { oid: root.info.oid, onlyDuplicates: false }); }
                        else if (a === "dups") Roon.muse("openPlaylist", { oid: root.info.oid, onlyDuplicates: !root.info.onlyDuplicates });
                        else { const c = Object.assign({}, root.columns); c[a] = !c[a]; root.columns = c; }
                    }
                }
            }
            ArcDownloadButton { type: "playlist"; itemId: String(root.info.oid || ""); downloadable: !!root.info.downloadable }
            DIconButton {
                id: plMore
                icon: "more_horiz"
                variant: "tonal"
                tooltip: "More"
                Component.onCompleted: root.moreButton = plMore
                onClicked: root.itemMenu("playlist", root.info.oid || "", plMore, { play: false, title: root.info.title })
            }
        }
      }
    }
    ImproverDialog { id: improverItems }

    Popup {
        id: improveDialog
        focus: true
        modal: true
        dim: true
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        width: Math.min(480, parent ? parent.width - 48 : 480)
        padding: Ui.spacingXL
        background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
        Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
                NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
            }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
        }
        onAboutToShow: if (root.info.oid) Roon.loadPlaylistImprover(root.info.oid)
        onClosed: if (root.info.oid) Roon.releasePlaylistImprover(root.info.oid)

        readonly property var categories: [
            { icon: "warning", title: "Unavailable tracks", count: root.improver.unavailable || 0, zero: "0 missing tracks found", one: "1 missing track found", many: " missing tracks found", label: "Missing track found" },
            { icon: "high_quality", title: "Upgrade quality", count: root.improver.quality || 0, zero: "0 quality upgrades found", one: "1 quality upgrade found", many: " quality upgrades found", label: "Upgrade quality" },
            { icon: "filter_none", title: "Remove duplicates", count: root.improver.duplicates || 0, zero: "0 duplicate tracks found", one: "1 duplicate track found", many: " duplicate tracks found", label: "Duplicate track will be removed" },
            { icon: "library_music", title: "Match to library", count: root.improver.library || 0, zero: "0 tracks matched to your library", one: "1 track matched to your library", many: " tracks matched to your library", label: "Matched to library" }
        ]

        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { text: "Improve playlist"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText {
                width: parent.width
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: root.improver.loading ? "Checking " + (root.info.title || "playlist") + "…"
                    : root.improver.failed ? "Roon couldn't look for improvements."
                    : (root.improver.total || 0) > 0 ? (root.improver.total + " improvements available for " + (root.info.title || "this playlist") + ".")
                    : "No improvements needed right now."
            }
            Column {
                width: parent.width
                spacing: 2
                Repeater {
                    model: improveDialog.categories
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: 72
                        first: index === 0
                        last: index === 3
                        // A row with improvements starts Roon's improver overlay for that kind.
                        interactive: modelData.count > 0
                        onClicked: { improveDialog.close(); improverItems.begin(root.info.oid, modelData.label); }
                        restColor: Theme.surfaceContainerLow
                        DIcon {
                            id: catIcon
                            anchors.verticalCenter: parent.verticalCenter
                            name: modelData.icon
                            color: modelData.count > 0 ? Theme.primary : Theme.onSurfaceVariant
                        }
                        Column {
                            anchors.left: catIcon.right
                            anchors.leftMargin: Ui.spacingM
                            anchors.right: catBadge.left
                            anchors.rightMargin: Ui.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: modelData.title; font.weight: Ui.fontWeightMedium }
                            StyledText {
                                width: parent.width
                                font.pixelSize: Ui.fontSizeSmall
                                color: Theme.onSurfaceVariant
                                text: modelData.count === 1 ? modelData.one : modelData.count > 1 ? modelData.count + modelData.many : modelData.zero
                            }
                        }
                        Rectangle {
                            id: catBadge
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.max(28, badgeLbl.implicitWidth + 16)
                            height: 28
                            radius: 14
                            color: modelData.count > 0 ? Theme.primaryContainer : Theme.surfaceContainerHighest
                            StyledText {
                                id: badgeLbl
                                anchors.centerIn: parent
                                text: modelData.count
                                font.pixelSize: Ui.fontSizeSmall
                                font.weight: Ui.fontWeightMedium
                                color: modelData.count > 0 ? Theme.onPrimaryContainer : Theme.onSurfaceVariant
                            }
                        }
                    }
                }
            }
            DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: improveDialog.close() }
        }
    }
}
