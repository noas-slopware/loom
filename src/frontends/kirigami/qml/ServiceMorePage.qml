import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A streaming shelf's MORE page (Roon's TIDAL list views): the service mark before the title and
// the whole list, fetched a page at a time as it scrolls. Albums, artists and mixes are a cover
// grid, playlists the wide cards three to a row, tracks a table (Track, Artist, Album, Length) with
// a Play now split on top (a click plays from that track onward). The Select button, Ctrl+click and ^A / ^D tick cells for
// Roon's selection bar. Refresh asks the service again.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property var spec: ({ service: "tidal", method: "", title: "", kind: "albums", args: {} })
    property int stamp: 0
    title: spec.title || "More"

    readonly property string serviceId: spec.service || "tidal"
    readonly property string kind: spec.kind || "albums"
    readonly property bool trackTable: kind === "tracks"
    readonly property var model: { page.stamp; return Roon.shelf(serviceId, spec.method || "", spec.args || {}); }
    readonly property bool compact: root.compact
    readonly property real gap: Kirigami.Units.largeSpacing
    readonly property string noun: kind === "tracks" ? "tracks" : kind === "artists" ? "artists" : kind === "albums" ? "albums"
                                 : kind === "mixes" ? "mixes" : kind === "genres" ? "genres" : kind === "moods" ? "moods" : "playlists"

    // nugs artist cards say "N Shows" ("1 Show").
    function showsText(row) {
        if (serviceId !== "nugs" || !row || row.shows === undefined)
            return "";
        return row.shows + (Number(row.shows) === 1 ? " Show" : " Shows");
    }
    function refreshNow() {
        Roon.refreshShelves();
        stamp++;
    }
    function reload() { stamp++; }
    function loadMore() {
        if (model && model.count < model.total && !model.loading)
            Roon.shelfMore(serviceId, spec.method || "", spec.args || {});
    }
    function trackOids() {
        const out = [];
        for (let i = 0; i < model.count; ++i) {
            const r = model.get(i);
            if (r && r.oid)
                out.push(r.oid);
        }
        return out.join(",");
    }
    function playTracks(how) {
        if (model.count)
            Roon.playHome("tracks", trackOids(), how);
    }
    // Roon's tracks_from_here: a click plays this track and the ones after it.
    function playFrom(index) {
        const out = [];
        for (let i = index; i < model.count; ++i) {
            const r = model.get(i);
            if (r && r.oid)
                out.push(r.oid);
        }
        if (out.length)
            Roon.playHome("tracks", out.join(","), "now");
    }

    // Roon's selection bar on a view-all page (SV-18): Select, Ctrl+click on a cell, ^A selects every loaded cell, ^D none.
    SelectionState {
        id: selState
        provider: function () {
            const out = [];
            for (let i = 0; i < page.model.count; ++i) {
                const r = page.model.get(i);
                if (r && r.oid)
                    out.push({ oid: r.oid, i: i, alt: r.oid, extra: r.key || "" });
            }
            return out;
        }
    }
    readonly property bool selectionActive: selState.active
    readonly property bool selectable: kind !== "genres" && kind !== "moods" && kind !== "decades"
    readonly property string barSurface: kind === "tracks" ? "tracks" : kind === "albums" ? "albums" : kind === "artists" ? "artists" : "playlists"
    readonly property string barKind: kind === "tracks" ? "track" : kind === "albums" ? "album" : kind === "artists" ? "artist" : "playlist"
    function selectAll() { if (selectable) selState.selectAll(); }
    function selectNone() { selState.selectNone(); }
    function pick(index, row) { selState.toggle(row.oid || "", index, "", row.key || ""); }
    // Screenshot hook ("servicemore@shotBar@2"): n cells ticked.
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) selState.toggle(model.get(i).oid, i, "", model.get(i).key); }
    onNavArgsChanged: if (navArgs && navArgs.spec) spec = navArgs.spec
    Component.onCompleted: loadMore()
    onModelChanged: Qt.callLater(loadMore)

    actions: [
        Kirigami.Action {
            visible: page.selectable
            icon.name: "edit-select-all"
            text: "Select"
            tooltip: "Select items (or Ctrl+click)"
            onTriggered: selState.active = true
        },
        Kirigami.Action {
            icon.name: "view-refresh"
            text: "Refresh"
            tooltip: "Refresh (F5)"
            onTriggered: page.refreshNow()
        }
    ]

    header: Controls.ToolBar {
        visible: selState.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            sel: selState
            surface: page.barSurface
            kind: page.barKind
            menuContext: page.kind === "tracks" ? "search" : "grid"
        }
    }

    GridView {
        id: view
        readonly property int columns: page.trackTable ? 1
            : page.kind === "playlists" ? (page.compact ? 1 : 3)
            : Math.max(2, Math.floor((width - page.gap) / (Kirigami.Units.gridUnit * (page.compact ? 8 : 10) + page.gap)))
        // Track rows: Track takes what is left after Artist, Album, Length and ⋮.
        readonly property real innerWidth: width - Kirigami.Units.largeSpacing * 2
        readonly property real colWidth: Math.floor(innerWidth * 0.22)
        readonly property real lengthWidth: Kirigami.Units.gridUnit * 3
        readonly property real moreWidth: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.gridUnit
        readonly property real titleWidth: innerWidth - Kirigami.Units.iconSizes.large - 2 * colWidth - lengthWidth - moreWidth - 4 * Kirigami.Units.largeSpacing

        cellWidth: page.trackTable ? width : Math.floor((width - page.gap) / columns)
        readonly property real inner: cellWidth - page.gap
        cellHeight: page.trackTable ? (page.compact ? Kirigami.Units.gridUnit * 3.6 : Kirigami.Units.gridUnit * 3.2)
                  : page.kind === "playlists" ? Math.round(inner * 0.62) + page.gap
                  : page.kind === "mixes" ? inner + Kirigami.Units.gridUnit * 3.6 + page.gap
                  : page.kind === "artists" ? inner + Kirigami.Units.gridUnit * 2 + page.gap
                  : inner + Kirigami.Units.gridUnit * 4.6 + page.gap
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: page.model
        onAtYEndChanged: if (atYEnd) page.loadMore()
        // A first page shorter than the window can't be scrolled to its end: fetch on.
        onContentHeightChanged: if (count > 0 && contentHeight <= height) page.loadMore()
        footer: Item {
            width: view.width
            height: Kirigami.Units.gridUnit * 3
            Controls.BusyIndicator {
                anchors.centerIn: parent
                running: !!page.model && (page.model.loading || page.model.count < page.model.total)
                visible: running
            }
        }

        header: ColumnLayout {
            width: view.width
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: page.gap
                spacing: Kirigami.Units.largeSpacing
                ServiceMark { service: page.serviceId; size: Kirigami.Units.gridUnit * 2.2; Layout.alignment: Qt.AlignVCenter }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 1
                        text: page.spec.title || ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: page.model ? (page.model.loading && page.model.count === 0 ? "Loading…" : page.model.total + " " + page.noun) : ""
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                PlaySplitButton {
                    visible: page.trackTable && !page.compact
                    kind: "tracks"
                    hows: ["now", "shuffle", "next", "queue"]
                    enabled: page.model && page.model.count > 0
                    Layout.alignment: Qt.AlignVCenter
                    onPlay: how => page.playTracks(how)
                }
            }
            PlaySplitButton {
                visible: page.trackTable && page.compact
                kind: "tracks"
                hows: ["now", "shuffle", "next", "queue"]
                enabled: page.model && page.model.count > 0
                Layout.leftMargin: page.gap
                onPlay: how => page.playTracks(how)
            }
            // Track table header.
            RowLayout {
                visible: page.trackTable && !page.compact
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing
                Controls.Label { Layout.preferredWidth: Kirigami.Units.iconSizes.large + Kirigami.Units.largeSpacing + view.titleWidth; text: "Track"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                Controls.Label { Layout.preferredWidth: view.colWidth; text: "Artist"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                Controls.Label { Layout.preferredWidth: view.colWidth; text: "Album"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                Controls.Label { Layout.preferredWidth: view.lengthWidth; horizontalAlignment: Text.AlignRight; text: "Length"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                Item { Layout.preferredWidth: view.moreWidth }
            }
            Kirigami.Separator { visible: page.trackTable && !page.compact; Layout.fillWidth: true }
        }

        delegate: page.trackTable ? trackDelegate
                : page.kind === "playlists" ? playlistDelegate
                : page.kind === "mixes" ? mixDelegate : albumDelegate
    }

    Component {
        id: albumDelegate
        Item {
            id: cell
            required property var model
            required property int index
            readonly property var row: { cell.model.title; return page.model.get(cell.index); }
            width: view.cellWidth
            height: view.cellHeight
            AlbumCell {
                x: page.gap
                width: view.inner
                imageKey: cell.model.image
                overline: cell.model.date || ""
                title: cell.model.title
                subtitle: cell.model.artist || page.showsText(cell.row)
                detail: cell.model.format || ""
                circle: cell.model.kind === "artist" || page.kind === "artists"
                explicitContent: cell.model.explicit === true
                tidal: cell.model.tidal === true
                inLibrary: cell.model.inLibrary === true
                compilation: cell.model.compilation === true
                playable: cell.model.kind !== "artist" && page.kind !== "artists"
                menuKind: cell.model.kind === "artist" || page.kind === "artists" ? "artist" : "album"
                menuOid: cell.model.oid || ""
                menuKey: cell.model.key || ""
                selectMode: selState.active
                picked: selState.isPicked(cell.model.oid || "")
                onClicked: selState.active ? page.pick(cell.index, cell.model)
                         : (cell.model.kind === "artist" || page.kind === "artists") ? root.openArtist(cell.model.key) : root.openAlbum(cell.model.key)
                onCtrlClicked: page.pick(cell.index, cell.model)
                onPlayClicked: Roon.playAlbum(cell.model.key, "now")
            }
        }
    }
    Component {
        id: playlistDelegate
        Item {
            id: cell
            required property var model
            required property int index
            width: view.cellWidth
            height: view.cellHeight
            ServicePlaylistCard {
                x: page.gap
                width: view.inner
                height: Math.round(view.inner * 0.62)
                service: page.serviceId
                imageKey: cell.model.image
                title: cell.model.title
                menuOid: cell.model.oid || ""
                selectMode: selState.active
                picked: selState.isPicked(cell.model.oid || "")
                onClicked: selState.active ? page.pick(cell.index, cell.model) : root.openPlaylist(cell.model.oid)
                onCtrlClicked: page.pick(cell.index, cell.model)
                onPlayClicked: Roon.playHome("playlist", cell.model.oid)
            }
        }
    }
    Component {
        id: mixDelegate
        Item {
            id: cell
            required property var model
            required property int index
            width: view.cellWidth
            height: view.cellHeight
            ServiceMixCard {
                x: page.gap
                width: view.inner
                imageKey: cell.model.image
                title: cell.model.title
                subtitle: cell.model.subtitle || ""
                menuOid: cell.model.oid || ""
                selectMode: selState.active
                picked: selState.isPicked(cell.model.oid || "")
                onClicked: selState.active ? page.pick(cell.index, cell.model) : root.openPlaylist(cell.model.oid)
                onCtrlClicked: page.pick(cell.index, cell.model)
                onPlayClicked: Roon.playHome("playlist", cell.model.oid)
            }
        }
    }
    Component {
        id: trackDelegate
        Controls.ItemDelegate {
            id: row
            required property var model
            required property int index
            width: view.cellWidth
            height: view.cellHeight
            hoverEnabled: true
            leftPadding: Kirigami.Units.largeSpacing
            rightPadding: Kirigami.Units.smallSpacing
            onPressed: hold.consumed = false
            onClicked: {
                if (hold.consumed)
                    return;
                if (selState.active)
                    page.pick(row.index, row.model);
                else if (model.oid)
                    page.playFrom(row.index);
            }
            ContextTrigger {
                id: hold
                menuKind: "track"
                menuOid: row.model.oid || ""
                menuContext: "search"
                menuHint: ({ title: row.model.title, subtitle: row.model.artist || "", image: row.model.image || "" })
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.CheckBox {
                    visible: selState.active
                    checked: selState.isPicked(row.model.oid || "")
                    onToggled: page.pick(row.index, row.model)
                }
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                    Layout.preferredHeight: Kirigami.Units.iconSizes.large
                    imageKey: row.model.image
                    requestSize: 120
                }
                // Desktop: Track, Artist, Album as columns. Phone: title over "artist · album".
                RowLayout {
                    Layout.preferredWidth: view.titleWidth
                    Layout.fillWidth: page.compact
                    spacing: Kirigami.Units.smallSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        ServiceTitleLine {
                            Layout.fillWidth: true
                            title: row.model.title
                            service: page.serviceId
                            explicitContent: row.model.explicit === true
                            tidal: row.model.tidal === true
                            inLibrary: row.model.inLibrary === true
                            showSourceMarks: !page.compact
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: page.compact
                            text: [row.model.artist || "", row.model.album || ""].filter(s => s !== "").join(" · ")
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                }
                LinkText {
                    visible: !page.compact
                    Layout.preferredWidth: view.colWidth
                    text: row.model.artist || ""
                    href: row.model.artistKey ? Router.href("artist", row.model.artistKey) : ""
                    baseColor: Kirigami.Theme.disabledTextColor
                }
                LinkText {
                    visible: !page.compact
                    Layout.preferredWidth: view.colWidth
                    text: row.model.album || ""
                    href: row.model.albumKey ? Router.href("album", row.model.albumKey) : ""
                    baseColor: Kirigami.Theme.disabledTextColor
                }
                Controls.Label {
                    Layout.preferredWidth: page.compact ? implicitWidth : view.lengthWidth
                    horizontalAlignment: Text.AlignRight
                    text: row.model.length || ""
                    color: Kirigami.Theme.disabledTextColor
                    font.features: { "tnum": 1 }
                }
                Controls.ToolButton {
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: if (row.model.oid)
                        root.openContextMenu("track", row.model.oid, { context: "search", title: row.model.title, subtitle: row.model.artist || "", image: row.model.image || "" })
                }
            }
        }
    }
}
