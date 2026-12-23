import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's tag details: the tag's icon, name and what it holds ("4 albums, 2 tracks"), Play
// (Roon's play_tags: the tag's music, Shuffle, Start radio) and Filter; then one section per
// kind in Roon's card order: albums, artists, composers, tracks, genres, compositions, tags,
// playlists. Empty: "This tag is empty."
Item {
    id: root
    property string tagId
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal openGenre(string name)
    signal openTag(string id)
    signal trackMenu(string oid, var anchorItem, var hint)
    signal itemMenu(string kind, string oid, var anchorItem, var hint)

    readonly property var info: Roon.tagInfo
    // Roon's tag page rows open their menu with the tag, which adds "Remove from tag".
    function rowHint() { return { context: "tagItem", tagOid: root.info.oid || root.info.id || "" }; }
    readonly property var items: Roon.list("tagItems")
    readonly property real margin: Ui.spacingXL
    property bool filtering: false
    // The shell's "/" shortcut: show the Filter field (it takes the focus when it appears).
    function focusFilter() { filtering = true; }
    property string filter: ""
    readonly property bool current: info.id === root.tagId

    // Opening another tag from a tag page (or back/forward between two) keeps this page and
    // changes tagId: ask the Core for the new one each time.
    Component.onCompleted: Roon.openTag(root.tagId)
    onTagIdChanged: if (root.tagId !== "") { root.filter = ""; root.filtering = false; Roon.openTag(root.tagId); }
    onFilterChanged: if (filterInput.text !== root.filter) filterInput.text = root.filter

    // Rows of one kind, filtered (client side, by title and subtitle).
    function rowsOf(kind) {
        const out = [];
        if (!root.current)
            return out;
        const f = root.filter.trim().toLowerCase();
        for (let i = 0; i < root.items.count; i++) {
            const r = root.items.get(i);
            if (r.kind !== kind)
                continue;
            if (f !== "" && (r.title || "").toLowerCase().indexOf(f) < 0 && (r.subtitle || "").toLowerCase().indexOf(f) < 0)
                continue;
            out.push(r);
        }
        return out;
    }
    // Roon's subtitle: the counts it holds ("4 albums, 2 tracks, 1 artist").
    readonly property string summary: {
        const c = info.counts || {};
        const names = [["album", "album", "albums"], ["artist", "artist", "artists"], ["composer", "composer", "composers"],
                       ["track", "track", "tracks"], ["genre", "genre", "genres"], ["work", "composition", "compositions"],
                       ["tag", "tag", "tags"], ["playlist", "playlist", "playlists"]];
        const parts = [];
        for (const [k, one, many] of names)
            if (c[k])
                parts.push(c[k] + " " + (c[k] === 1 ? one : many));
        return parts.join(", ");
    }
    // Recomputed when the items change.
    property int revision: 0
    Connections { target: root.items; function onCountChanged() { root.revision++; } function onDataChanged() { root.revision++; } }
    readonly property var sections: {
        root.revision;
        root.filter;
        root.current;
        return [
            { kind: "album", title: "Albums", rows: rowsOf("album") },
            { kind: "artist", title: "Artists", rows: rowsOf("artist") },
            { kind: "composer", title: "Composers", rows: rowsOf("composer") },
            { kind: "track", title: "Tracks", rows: rowsOf("track") },
            { kind: "genre", title: "Genres", rows: rowsOf("genre") },
            { kind: "work", title: "Compositions", rows: rowsOf("work") },
            { kind: "tag", title: "Tags", rows: rowsOf("tag") },
            { kind: "playlist", title: "Playlists", rows: rowsOf("playlist") }
        ].filter(s => s.rows.length > 0);
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: body.height + Ui.spacingXXL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}

        Column {
            id: body
            x: root.margin
            width: flick.width - root.margin * 2
            spacing: Ui.spacingXL

            // Hero: big tag icon, name, what it holds, Play + Filter.
            // Compact windows stack the hero: the tag icon, then the name and the buttons.
            Flow {
                width: parent.width
                spacing: Ui.spacingXL
                Rectangle {
                    id: badge
                    width: Ui.compact ? 96 : 160; height: width
                    radius: Theme.radius("xl")
                    color: Theme.secondaryContainer
                    clip: true
                    readonly property var samples: root.info.sampleImages || []
                    DIcon { visible: badge.samples.length === 0; anchors.centerIn: parent; name: root.info.smart ? "auto_awesome" : "sell"; size: 72; color: Theme.onSecondaryContainer }
                    // Roon's header mosaic: up to four covers of what the tag holds.
                    Grid {
                        visible: badge.samples.length > 0
                        anchors.fill: parent
                        columns: badge.samples.length > 1 ? 2 : 1
                        Repeater {
                            model: badge.samples.length > 1 ? badge.samples.slice(0, 4).concat(badge.samples.length === 3 ? [badge.samples[0]] : []).slice(0, 4) : badge.samples
                            delegate: CoverArt { required property var modelData; width: badge.samples.length > 1 ? badge.width / 2 : badge.width; height: width; imageKey: modelData; radius: 0 }
                        }
                    }
                }
                Column {
                    width: Ui.compact ? parent.width : parent.width - badge.width - Ui.spacingXL
                    topPadding: Ui.compact ? 0 : Math.max(0, (badge.height - childrenRect.height) / 2)
                    spacing: Ui.spacingL
                    PageHeader {
                        width: parent.width
                        title: root.current && root.info.name ? root.info.name : root.info.state === "notfound" ? "Tag" : ""
                        subtitle: {
                            if (!root.current || root.info.state === "loading")
                                return "";
                            const bits = [];
                            if (root.info.smart) bits.push("Smart tag");
                            if (root.info.shared) bits.push("Shared");
                            if (root.info.countsText || root.summary) bits.push(root.info.countsText || root.summary);
                            return bits.join(" · ");
                        }
                    }
                    Item {
                        width: parent.width
                        height: 40
                        visible: root.current && root.info.state === "ready"
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Ui.spacingS
                            DSplitButton {
                                // Settings > Play actions, "Tags".
                                readonly property var spec: Ui.playButton("tags")
                                visible: (root.info.smart || root.info.count > 0) && !spec.empty
                                anchors.verticalCenter: parent.verticalCenter
                                text: spec.text
                                iconName: spec.icon
                                hasMenu: spec.hasMenu
                                menuItems: spec.menu
                                onClicked: Roon.playTag(spec.first)
                                onMenuTriggered: a => Roon.playTag(a)
                            }
                            // Roon's "View all" (menu_view_all_tag): the browsers with this tag as their Focus.
                            DButton {
                                id: viewAll
                                readonly property var c: root.info.counts || ({})
                                readonly property var entries: [["artists", "View all artists", c.artist], ["albums", "View all albums", c.album], ["tracks", "View all tracks", c.track],
                                                                ["composers", "View all composers", c.composer], ["compositions", "View all compositions", c.work]].filter(e => (e[2] || 0) > 0)
                                visible: entries.length > 0
                                anchors.verticalCenter: parent.verticalCenter
                                variant: "tonal"
                                text: "View all"
                                iconName: "arrow_drop_down"
                                iconTrailing: true
                                onClicked: viewAllMenu.open()
                                DMenu {
                                    id: viewAllMenu
                                    y: viewAll.height
                                    items: viewAll.entries.map(e => ({ text: e[1], action: e[0] }))
                                    onTriggered: a => {
                                        const f = [{ column: "tags", id: String(root.info.oid || root.info.id || ""), text: root.info.name || "", exclude: false }];
                                        if (a === "albums") Roon.setAlbumsView({ focus: f, favorites: false, filter: "" });
                                        else Roon.setBrowserView(a === "compositions" ? "works" : a, { favorites: false, focus: f, filter: "" });
                                        Window.window.navigate(a, {});
                                    }
                                }
                            }
                            DIconButton {
                                id: tagMore
                                anchors.verticalCenter: parent.verticalCenter
                                icon: "more_horiz"
                                variant: "tonal"
                                tooltip: "More"
                                onClicked: root.itemMenu("tag", root.info.oid || root.info.id || "", tagMore, { title: root.info.name || "", play: false })
                            }
                            DIconButton {
                                visible: !root.info.smart && Roon.features.playlistTools
                                anchors.verticalCenter: parent.verticalCenter
                                icon: root.info.shared ? "person" : "group"
                                variant: "tonal"
                                tooltip: root.info.shared ? "Assign to my profile" : "Make shared (all profiles)"
                                onClicked: root.toggleShared()
                            }
                        }
                        Row {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Ui.spacingXS
                            visible: (root.info.count || 0) > 0
                            Rectangle {
                                visible: root.filtering
                                onVisibleChanged: if (visible) filterInput.forceActiveFocus()
                                width: 220
                                height: Ui.buttonHeightXS
                                radius: height / 2
                                color: Theme.surfaceContainerHighest
                                anchors.verticalCenter: parent.verticalCenter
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
                                    onTextEdited: root.filter = text
                                    Keys.onEscapePressed: { root.filter = ""; root.filtering = false; }
                                }
                            }
                            DButton {
                                variant: root.filtering ? "filled" : "tonal"
                                text: "Filter"
                                iconName: "search"
                                buttonHeight: Ui.buttonHeightXS
                                onClicked: {
                                    root.filtering = !root.filtering;
                                    if (root.filtering)
                                        filterInput.forceActiveFocus();
                                    else
                                        root.filter = "";
                                }
                            }
                        }
                    }
                }
            }

            LoadingState { width: parent.width; visible: !root.current || root.info.state === "loading" }
            EmptyState {
                width: parent.width
                visible: root.current && (root.info.state === "notfound" || root.info.state === "error"
                         || (root.info.state === "ready" && (root.info.smart || root.info.count === 0 || root.sections.length === 0)))
                icon: root.info.smart ? "auto_awesome" : "sell"
                text: root.info.state === "notfound" ? "This tag was not found in your library."
                    : root.info.state === "error" ? "Loom couldn't open this tag (" + (root.info.status || "") + ")."
                    : root.info.smart ? "Roon fills this smart tag from its rules."
                    : root.filter !== "" ? "Nothing in this tag matches “" + root.filter + "”."
                    : "This tag is empty."
                hint: root.info.smart ? "Play it to hear what it holds right now."
                    : root.info.state === "ready" && root.filter === "" ? "Add albums, tracks or artists to it from their pages." : ""
            }

            Repeater {
                model: root.sections
                delegate: Column {
                    id: section
                    required property var modelData
                    width: body.width
                    spacing: Ui.spacingM
                    readonly property bool grid: modelData.kind === "album" || modelData.kind === "artist" || modelData.kind === "composer"
                    Item {
                        width: parent.width
                        height: 40
                        StyledText {
                            anchors.verticalCenter: parent.verticalCenter
                            text: section.modelData.title
                            font.pixelSize: Ui.fontSizeXLarge
                            font.weight: Ui.fontWeightMedium
                        }
                        StyledText {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: section.modelData.rows.length
                            color: Theme.onSurfaceVariant
                            font.features: { "tnum": 1 }
                        }
                    }
                    // Covers and portraits: a wrapping grid of Roon's cells.
                    Flow {
                        visible: section.grid
                        width: parent.width
                        readonly property int columns: Math.max(2, Math.floor((width + Ui.spacingXL) / (Ui.coverCell + Ui.spacingXL)))
                        readonly property real cell: (width - (columns - 1) * Ui.spacingXL) / columns
                        spacing: Ui.spacingXL
                        Repeater {
                            model: section.grid ? section.modelData.rows : []
                            delegate: AlbumCell {
                                required property var modelData
                                width: parent.cell
                                circle: section.modelData.kind !== "album"
                                imageKey: modelData.image || ""
                                title: modelData.title || ""
                                subtitle: modelData.subtitle || ""
                                detail: modelData.detail || ""
                                compilation: !!modelData.compilation; row: modelData; rating: modelData.rating !== undefined ? modelData.rating : -1; isPick: !!modelData.isPick
                                onClicked: section.modelData.kind === "album" ? root.openAlbum(modelData.key) : root.openArtist(modelData.key)
                                menuKind: section.modelData.kind === "album" ? "album" : section.modelData.kind === "composer" ? "composer" : "artist"
                                menuOid: modelData.oid || ""
                                menuHint: section.modelData.kind === "album" ? ({ context: "tagItem", tagOid: root.info.oid || root.info.id || "", title: modelData.title || "", subtitle: modelData.subtitle || "", image: modelData.image || "", albumKey: modelData.key })
                                                                             : ({ context: "tagItem", tagOid: root.info.oid || root.info.id || "", title: modelData.title || "", image: modelData.image || "", round: true })
                                onPlayClicked: Roon.playAlbum(modelData.key, "now")   // albums only: portraits have no play button
                            }
                        }
                    }
                    // Everything else: segmented rows.
                    Column {
                        visible: !section.grid
                        width: parent.width
                        spacing: 2
                        Repeater {
                            model: section.grid ? [] : section.modelData.rows
                            delegate: ListRow {
                                id: row
                                required property var modelData
                                required property int index
                                width: parent.width
                                height: 72
                                first: index === 0
                                last: index === section.modelData.rows.length - 1
                                readonly property string kind: section.modelData.kind
                                // Compositions have no page here yet: their rows only show what is tagged.
                                enabled: kind !== "work"
                                // Right-click / long-press: genre, tag and playlist rows have their own menus (by object id; the tag page's tag
                                // is what "Remove from tag" takes the row out of). Tracks open theirs below.
                                menuKind: kind === "genre" || kind === "tag" || kind === "playlist" ? kind : ""
                                menuOid: modelData.oid || ""
                                menuHint: ({ context: "tagItem", tagOid: root.info.oid || root.info.id || "", title: modelData.title || "", play: false })
                                onContextRequested: (x, y) => { if (kind === "track") root.trackMenu(modelData.oid, row.pointerAt(x, y), root.rowHint()); }
                                selected: kind === "track" && !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                                onClicked: {
                                    switch (row.kind) {
                                    case "track": Roon.trackAction(row.modelData.oid, "now"); break;
                                    case "playlist": root.openPlaylist(row.modelData.oid); break;
                                    case "genre": root.openGenre(row.modelData.title); break;
                                    case "tag": root.openTag(row.modelData.key); break;
                                    }
                                }
                                Row {
                                    anchors.left: parent.left
                                    anchors.right: rowTrail.left
                                    anchors.rightMargin: Ui.spacingL
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: Ui.spacingL
                                    CoverArt {
                                        visible: row.kind === "track" || row.kind === "playlist"
                                        width: 44; height: 44
                                        anchors.verticalCenter: parent.verticalCenter
                                        radius: Theme.radius("s")
                                        requestSize: 88
                                        imageKey: row.modelData.image || ""
                                        placeholderIcon: row.kind === "playlist" ? "queue_music" : "music_note"
                                    }
                                    Rectangle {
                                        visible: !(row.kind === "track" || row.kind === "playlist")
                                        width: 44; height: 44
                                        radius: Theme.radius("s")
                                        color: Theme.secondaryContainer
                                        anchors.verticalCenter: parent.verticalCenter
                                        DIcon {
                                            anchors.centerIn: parent
                                            name: row.kind === "genre" ? "category" : row.kind === "work" ? "library_music" : "sell"
                                            color: Theme.onSecondaryContainer
                                        }
                                    }
                                    Column {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width - 44 - Ui.spacingL
                                        StyledText { width: parent.width; text: row.modelData.title || ""; font.pixelSize: Ui.fontSizeLarge }
                                        StyledText {
                                            width: parent.width
                                            visible: text !== ""
                                            text: [row.modelData.subtitle || "", row.modelData.detail || ""].filter(s => s !== "").join(" · ")
                                            color: Theme.onSurfaceVariant
                                        }
                                    }
                                }
                                Row {
                                    id: rowTrail
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: Ui.spacingS
                                    StyledText {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: row.modelData.trailing || ""
                                        color: Theme.onSurfaceVariant
                                        font.features: { "tnum": 1 }
                                    }
                                    DIconButton {
                                        id: moreButton
                                        visible: row.kind === "track"
                                        icon: "more_horiz"
                                        tooltip: "More"
                                        onClicked: root.trackMenu(row.modelData.oid, moreButton, root.rowHint())
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    // Profile ownership of the tag (Make shared / Assign to my profile).
    function toggleShared() {
        const oid = root.info.oid || root.info.id || "";
        if (root.info.shared) {
            const prof = (Roon.profiles || []).find(p => p.active);
            Roon.setTagOwner(oid, prof ? String(prof.oid || prof.id || "") : "");
        } else {
            Roon.setTagOwner(oid, "");
        }
    }
    // Roon's pinned title bar (scrolls back to the top).
    PinnedTitle { flick: flick; title: root.info.name || ""; threshold: 180 }
}
