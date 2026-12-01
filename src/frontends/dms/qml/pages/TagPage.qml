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
    signal trackMenu(string oid, var anchorItem)

    readonly property var info: Roon.tagInfo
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
                    DIcon { anchors.centerIn: parent; name: root.info.smart ? "auto_awesome" : "sell"; size: 72; color: Theme.onSecondaryContainer }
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
                                return "Loading…";
                            const bits = [];
                            if (root.info.smart) bits.push("Smart tag");
                            if (root.info.shared) bits.push("Shared");
                            if (root.summary) bits.push(root.summary);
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
                                visible: root.info.smart || root.info.count > 0
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Play now"
                                iconName: "play_arrow"
                                menuItems: [
                                    { text: "Shuffle", icon: "shuffle", action: "shuffle" },
                                    { text: "Start radio", icon: "radio", action: "radio" }
                                ]
                                onClicked: Roon.playTag("now")
                                onMenuTriggered: a => Roon.playTag(a)
                            }
                            DIconButton {
                                id: tagMore
                                visible: !root.info.smart
                                anchors.verticalCenter: parent.verticalCenter
                                icon: "more_horiz"
                                variant: "tonal"
                                tooltip: "More"
                                onClicked: tagMenu.openAt(tagMore, [
                                    { text: "Rename tag…", icon: "edit", action: "rename" },
                                    { text: root.info.shared ? "Assign to my profile" : "Make shared (all profiles)", icon: root.info.shared ? "person" : "group", action: "toggleShared" },
                                    { text: "Delete tag…", icon: "delete", action: "delete" }
                                ])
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

            EmptyState {
                width: parent.width
                visible: root.current && (root.info.state === "notfound" || root.info.state === "error"
                         || (root.info.state === "ready" && (root.info.smart || root.info.count === 0 || root.sections.length === 0)))
                icon: root.info.smart ? "auto_awesome" : "sell"
                text: root.info.state === "notfound" ? "This tag was not found in your library."
                    : root.info.state === "error" ? "Roon couldn't open this tag (" + (root.info.status || "") + ")."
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
                                compilation: !!modelData.compilation; rating: modelData.rating !== undefined ? modelData.rating : -1; isPick: !!modelData.isPick
                                onClicked: section.modelData.kind === "album" ? root.openAlbum(modelData.key) : root.openArtist(modelData.key)
                                menuKind: section.modelData.kind === "album" ? "album" : "artist"
                                menuOid: modelData.oid || ""
                                menuHint: section.modelData.kind === "album" ? ({ title: modelData.title || "", subtitle: modelData.subtitle || "", image: modelData.image || "", albumKey: modelData.key })
                                                                             : ({ title: modelData.title || "", image: modelData.image || "", round: true })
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
                                onContextRequested: (x, y) => { if (kind === "track") root.trackMenu(modelData.oid, row.pointerAt(x, y)); }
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
                                        onClicked: root.trackMenu(row.modelData.oid, moreButton)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    DMenu {
        id: tagMenu
        onTriggered: action => {
            const oid = root.info.oid || root.info.id || "";
            if (action === "rename") {
                renameTagInput.text = root.info.name || "";
                renameTagDialog.open();
            } else if (action === "toggleShared") {
                if (root.info.shared) {
                    const prof = (Roon.profiles || []).find(p => p.active);
                    Roon.setTagOwner(oid, prof ? String(prof.oid || prof.id || "") : "");
                } else {
                    Roon.setTagOwner(oid, "");
                }
            } else if (action === "delete") {
                deleteTagDialog.open();
            }
        }
    }
    Popup {
        id: renameTagDialog
        focus: true
        modal: true; dim: true; parent: Overlay.overlay; anchors.centerIn: Overlay.overlay
        width: Math.min(440, parent ? parent.width - 48 : 440)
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
        onOpened: { renameTagInput.forceActiveFocus(); renameTagInput.selectAll(); }
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { text: "Rename tag"; font.pixelSize: Ui.fontSizeXXLarge }
            Rectangle {
                width: parent.width; height: 48; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest
                border.width: renameTagInput.activeFocus ? 2 : 0
                border.color: Theme.primary
                TextInput {
                    id: renameTagInput
                    anchors.fill: parent; anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                    verticalAlignment: TextInput.AlignVCenter; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurface; clip: true
                    onAccepted: if (text.trim() !== "") { Roon.renameTag(root.info.oid || root.info.id || "", text.trim()); renameTagDialog.close(); }
                }
            }
            Row {
                anchors.right: parent.right; spacing: Ui.spacingS
                DButton { variant: "text"; text: "Cancel"; onClicked: renameTagDialog.close() }
                DButton { variant: "text"; text: "Save"; enabled: renameTagInput.text.trim() !== ""; onClicked: { Roon.renameTag(root.info.oid || root.info.id || "", renameTagInput.text.trim()); renameTagDialog.close(); } }
            }
        }
    }
    Popup {
        id: deleteTagDialog
        focus: true
        modal: true; dim: true; parent: Overlay.overlay; anchors.centerIn: Overlay.overlay
        width: Math.min(440, parent ? parent.width - 48 : 440)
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
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { text: "Delete tag"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText {
                width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant
                text: "Are you sure you want to delete the tag \"" + (root.info.name || "") + "\"?"
            }
            Row {
                anchors.right: parent.right; spacing: Ui.spacingS
                DButton { variant: "text"; text: "Cancel"; onClicked: deleteTagDialog.close() }
                DButton { variant: "text"; text: "Delete"; onClicked: { Roon.deleteTag(root.info.oid || root.info.id || ""); deleteTagDialog.close(); } }
            }
        }
    }
}
