import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// One playlist, like Roon's: the cover, the name, "181 Tracks | 12 hours", Play now split (Shuffle,
// Add next, Queue), the Improve chip (on your own non-smart playlists) with its dialog, ⋮, then the
// table: ▶ (bars on the playing track), cover, Track, Length, Artist, Album (links) and a gear to
// pick the columns, ⋮ per row (with Remove from playlist). A click plays from that track. On a
// phone rows are two lines. Roon has no playlist reordering for us to call, so there is no drag handle.
Kirigami.ScrollablePage {
    id: page
    property string filterText: ""        // narrows the tracks shown (Roon's Filter on the Track, Artist and Album columns)
    property var navArgs: ({})
    title: info.title || "Playlist"

    readonly property var info: Roon.playlistInfo || ({})
    readonly property var rows: Roon.list("playlist")
    readonly property var imp: Roon.playlistImprover || ({})
    readonly property bool compact: root.compact
    readonly property bool reorderable: !!info.editable && !info.smart
    // The playlist as My Playlists knows it (cover, owner...); re-read when the lists change.
    readonly property var meta: { Roon.playlistCount; Roon.playlists.count; return Roon.playlistRow(info.oid || "") || ({}); }
    readonly property string countText: (info.subtitle || "").replace(/(\d+) track(s?)/, "$1 Track$2").replace(", ", " | ")
    readonly property real gu: Kirigami.Units.gridUnit
    readonly property real colGap: Kirigami.Units.largeSpacing
    readonly property real lengthWidth: gu * 3.5
    readonly property real playWidth: Kirigami.Units.iconSizes.smallMedium
    readonly property real coverSize: Kirigami.Units.iconSizes.large
    readonly property real moreWidth: Kirigami.Units.iconSizes.smallMedium + gu
    readonly property var chosen: columnSettings.columns.split(",")
    readonly property bool showLength: chosen.indexOf("length") >= 0
    readonly property bool showArtist: chosen.indexOf("artist") >= 0
    readonly property bool showAlbum: chosen.indexOf("album") >= 0
    // Row content sits inside the ItemDelegate's padding (largeSpacing each side).
    readonly property real innerWidth: list.width - probe.leftPadding - probe.rightPadding
    readonly property int extraCols: (showArtist ? 1 : 0) + (showAlbum ? 1 : 0)
    readonly property real colWidth: Math.floor(innerWidth * 0.22)
    readonly property real trackWidth: innerWidth - (reorderable ? playWidth + colGap : 0) - playWidth - coverSize - (showLength ? lengthWidth : 0) - extraCols * colWidth
                                     - moreWidth - colGap * (3 + (showLength ? 1 : 0) + extraCols + 1)

    function reload() {
        const oid = navArgs && navArgs.oid ? navArgs.oid : (info.oid || "");
        if (oid)
            Roon.openPlaylist(oid);
    }
    function play(how) { Roon.playPlaylist(how); }
    // Roon's selection bar: Select (or Ctrl+click) ticks rows (keyed by the playlist item; Play and ⋯ act on their tracks);
    // Remove shows when the playlist isn't read-only and the window isn't a phone's.
    SelectionState {
        id: selState
        provider: function () { const out = []; for (let i = 0; i < page.rows.count; i++) { const r = page.rows.get(i); if (page.rowMatches(r)) out.push({ oid: r.key, i: i, alt: r.oid }); } return out; }
    }
    property var headerBar: null
    // The Filter above the table: only the rows it shows are the rows Select all takes.
    function rowMatches(m) {
        const f = filterText.trim().toLowerCase();
        return f === "" || [m.title, artistOf(m), m.detail, m.albumTitle].some(t => String(t || "").toLowerCase().indexOf(f) >= 0);
    }
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) { const r = rows.get(i); selState.toggle(r.key, i, r.oid); } }
    function shotMenu() { shotBar(2); Qt.callLater(() => page.headerBar.openMenu(null)); }
    function shotRemove() { shotBar(2); page.headerBar.shotAsk("remove"); }
    header: Controls.ToolBar {
        visible: selState.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            id: playlistBar
            sel: selState
            surface: "playlist"
            kind: "playlistItem"
            playKind: "track"
            menuContext: "playlistItem"
            Component.onCompleted: page.headerBar = playlistBar
        }
    }
    function openImprover() { improveDialog.open(); }
    function openColumns() { if (list.headerItem) list.headerItem.openColumns(); }
    function openMenu() {
        if (info.oid)
            Router.window.openContextMenu("playlist", info.oid, { header: true, title: info.title || "", subtitle: info.subtitle || "", image: meta.image || "" });
    }
    function toggleColumn(id) {
        const cols = chosen.filter(c => c !== "" && c !== id);
        if (chosen.indexOf(id) < 0)
            cols.push(id);
        columnSettings.columns = cols.join(",");
    }
    // "3. CY8ER": the daemon numbers the artist line; the number belongs to the row, not the name.
    function artistOf(row) { return String(row.subtitle || "").replace(/^\d+\.\s*/, ""); }

    Settings {
        id: columnSettings
        category: "PlaylistTable"
        property string columns: "length,artist,album"
    }

    SheetDialog {
        id: improveDialog
        title: "Improve playlist"
        preferredWidth: Kirigami.Units.gridUnit * 24
        standardButtons: Kirigami.Dialog.Close
        readonly property var categories: [
            { icon: "dialog-warning", title: "Unavailable tracks", count: page.imp.unavailable || 0, zero: "0 missing tracks found" },
            { icon: "go-up", title: "Upgrade quality", count: page.imp.quality || 0, zero: "0 quality upgrades found" },
            { icon: "edit-copy", title: "Remove duplicates", count: page.imp.duplicates || 0, zero: "0 duplicate tracks found" },
            { icon: "folder-music", title: "Match to library", count: page.imp.library || 0, zero: "0 tracks matched to your library" }
        ]
        onAboutToShow: if (page.info.oid) Roon.loadPlaylistImprover(page.info.oid)
        onClosed: if (page.info.oid) Roon.releasePlaylistImprover(page.info.oid)
        ColumnLayout {
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: page.imp.loading ? "Checking " + (page.info.title || "the playlist") + "…"
                    : (page.imp.total || 0) > 0 ? page.imp.total + " improvements available for " + (page.info.title || "this playlist") + "."
                    : "No improvements needed right now."
            }
            Repeater {
                model: improveDialog.categories
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    hoverEnabled: false
                    focusPolicy: Qt.NoFocus
                    background: null
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                            source: modelData.icon
                            color: Kirigami.Theme.textColor
                            isMask: true
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: modelData.title; color: Kirigami.Theme.textColor; elide: Text.ElideRight }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: modelData.count > 0 ? Ui.plural(modelData.count, "track") + " found" : modelData.zero
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                                elide: Text.ElideRight
                            }
                        }
                        Controls.Label {
                            text: String(modelData.count)
                            font.weight: Font.DemiBold
                            color: modelData.count > 0 ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
        }
    }

    // A row's own padding, so the header lines up with the rows.
    Controls.ItemDelegate { id: probe; visible: false }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        property int dragFrom: -1
        property int dropOn: -1
        property real dragDy: 0
        // The header grows while the cover and the folder's details arrive; unless the user has
        // scrolled, keep the view at the top instead of letting the content slide under the toolbar.
        property bool pinTop: true
        onMovementStarted: pinTop = false
        onAtYBeginningChanged: if (atYBeginning) pinTop = true
        model: page.rows

        header: ColumnLayout {
            width: list.width
            spacing: Kirigami.Units.largeSpacing
            onHeightChanged: if (list.pinTop) Qt.callLater(list.positionViewAtBeginning)
            function openColumns() { chooser.open(); }

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing * 1.5
                CoverImage {
                    Layout.preferredWidth: page.gu * (page.compact ? 6 : 9)
                    Layout.preferredHeight: Layout.preferredWidth
                    Layout.alignment: Qt.AlignTop
                    imageKey: page.meta.image || ""
                    requestSize: 360
                    radius: Kirigami.Units.cornerRadius * 2
                    fallbackIcon: page.info.smart ? "tools-wizard" : "view-media-playlist"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 1
                        text: page.info.title || ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        text: page.countText
                        color: Kirigami.Theme.disabledTextColor
                    }
                    RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        PlaySplitButton {
                            kind: "playlist"
                            enabled: page.rows.count > 0
                            onPlay: how => page.play(how)
                        }
                        Controls.Button {
                            visible: !!page.info.editable && !page.info.smart
                            readonly property string label: (page.imp.total || 0) > 0 ? "Improve (" + page.imp.total + ")" : "Improve"
                            text: page.compact ? "" : label
                            icon.name: "tools-wizard"
                            display: page.compact ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                            Accessible.name: label
                            Controls.ToolTip.visible: hovered && page.compact
                            Controls.ToolTip.text: label
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: page.openImprover()
                        }
                        Controls.ToolButton {
                            visible: page.rows.count > 0
                            icon.name: "edit-select-all"
                            text: "Select"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: "Select tracks (or Ctrl+click)"
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: selState.active = true
                        }
                        Controls.ToolButton {
                            icon.name: "overflow-menu"
                            text: "More"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: page.openMenu()
                        }
                        Kirigami.SearchField {
                            visible: page.rows.count > 0
                            Layout.preferredWidth: Kirigami.Units.gridUnit * (page.compact ? 8 : 12)
                            placeholderText: "Filter"
                            text: page.filterText
                            onTextEdited: page.filterText = text
                        }
                    }
                }
            }

            // Table header: Track, Length, Artist, Album, and the gear.
            Controls.ItemDelegate {
                visible: !page.compact && page.rows.count > 0
                Layout.fillWidth: true
                enabled: true
                hoverEnabled: false
                focusPolicy: Qt.NoFocus
                background: null
                contentItem: RowLayout {
                spacing: page.colGap
                Item { visible: page.reorderable && !page.compact; Layout.preferredWidth: page.playWidth }
                Item { Layout.preferredWidth: page.playWidth }
                Item { Layout.preferredWidth: page.coverSize }
                HeadLabel { Layout.preferredWidth: page.trackWidth; text: "Track" }
                HeadLabel { visible: page.showLength; Layout.preferredWidth: page.lengthWidth; text: "Length"; alignRight: true }
                HeadLabel { visible: page.showArtist; Layout.preferredWidth: page.colWidth; text: "Artist" }
                HeadLabel { visible: page.showAlbum; Layout.preferredWidth: page.colWidth; text: "Album" }
                Controls.ToolButton {
                    id: gear
                    Layout.preferredWidth: page.moreWidth
                    icon.name: "configure"
                    text: "Columns"
                    display: Controls.AbstractButton.IconOnly
                    checked: chooser.visible
                    Controls.ToolTip.visible: hovered && !chooser.visible
                    Controls.ToolTip.text: "Choose columns"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: chooser.visible ? chooser.close() : chooser.open()
                    SheetPopup {
                        id: chooser
                        y: gear.height
                        x: gear.width - width
                        padding: Kirigami.Units.smallSpacing
                        closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
                        contentItem: ColumnLayout {
                            spacing: 0
                            Controls.CheckDelegate { Layout.fillWidth: true; text: "Track name"; checked: true; enabled: false }
                            Controls.CheckDelegate { Layout.fillWidth: true; text: "Length"; checked: page.showLength; onClicked: page.toggleColumn("length") }
                            Controls.CheckDelegate { Layout.fillWidth: true; text: "Artist"; checked: page.showArtist; onClicked: page.toggleColumn("artist") }
                            Controls.CheckDelegate { Layout.fillWidth: true; text: "Album"; checked: page.showAlbum; onClicked: page.toggleColumn("album") }
                            Kirigami.Separator { Layout.fillWidth: true }
                            Controls.ItemDelegate { Layout.fillWidth: true; text: "Restore defaults"; icon.name: "edit-undo"; onClicked: columnSettings.columns = "length,artist,album" }
                        }
                    }
                }
            }
            }
            Kirigami.Separator { visible: !page.compact && page.rows.count > 0; Layout.fillWidth: true }

            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: page.rows.count === 0 && !page.rows.loading
                iconName: "view-media-playlist"
                text: "This playlist is empty."
            }
            Controls.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: page.rows.count === 0 && page.rows.loading
                running: visible
            }
        }

        delegate: Controls.ItemDelegate {
            id: row
            required property int index
            required property var model
            // The Filter above the table: rows that don't match shrink to nothing.
            readonly property bool matches: page.rowMatches(model)
            visible: matches
            height: matches ? implicitHeight : 0
            readonly property bool nowPlaying: !!model.trackKey && model.trackKey === Roon.nowPlayingInfo.trackKey
            readonly property string artist: page.artistOf(model)
            readonly property bool dragging: list.dragFrom === index
            width: list.width
            hoverEnabled: true
            highlighted: nowPlaying || (selState.active && selState.isPicked(model.key)) || (list.dragFrom >= 0 && list.dropOn === index && !dragging)
            z: dragging ? 2 : 0
            opacity: dragging ? 0.88 : 1
            transform: Translate { y: row.dragging ? list.dragDy : 0 }
            onPressed: hold.consumed = false
            onClicked: {
                if (hold.consumed)
                    return;
                if (selState.active) selState.toggle(model.key, index, model.oid);
                else Roon.playPlaylist("now", model.key || "");
            }
            TapHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; selState.toggle(row.model.key, row.index, row.model.oid); }
            }
            ContextTrigger {
                id: hold
                menuKind: "track"
                menuOid: row.model.oid || ""
                menuHint: ({ context: "playlistItem", title: row.model.title || "", subtitle: row.artist, image: row.model.image || "", playlistItem: row.model.key || "" })
            }
            contentItem: RowLayout {
                spacing: page.colGap
                Controls.CheckBox {
                    visible: selState.active
                    checked: selState.isPicked(row.model.key)
                    focusPolicy: Qt.NoFocus
                    onClicked: selState.toggle(row.model.key, row.index, row.model.oid)
                }
                Item {
                    visible: page.reorderable && !page.compact
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    Layout.alignment: Qt.AlignVCenter
                    Kirigami.Icon {
                        anchors.fill: parent
                        source: "handle-sort"
                        isMask: true
                        color: Kirigami.Theme.disabledTextColor
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.OpenHandCursor
                        preventStealing: true
                        property real startY: 0
                        onPressed: mouse => {
                            startY = mapToItem(list.contentItem, 0, mouse.y).y;
                            list.dragFrom = row.index;
                            list.dropOn = row.index;
                            list.dragDy = 0;
                        }
                        onPositionChanged: mouse => {
                            if (list.dragFrom !== row.index)
                                return;
                            const curY = mapToItem(list.contentItem, 0, mouse.y).y;
                            list.dragDy = curY - startY;
                            const idx = list.indexAt(list.width / 2, Math.max(0, Math.min(list.contentHeight - 1, curY)));
                            if (idx >= 0)
                                list.dropOn = idx;
                        }
                        onReleased: {
                            const from = list.dragFrom, to = list.dropOn;
                            list.dragFrom = -1;
                            list.dropOn = -1;
                            list.dragDy = 0;
                            if (from >= 0 && to >= 0 && to !== from)
                                Roon.movePlaylistItem(page.rows.get(from).key || "", page.rows.get(to).key || "");
                        }
                        onCanceled: { list.dragFrom = -1; list.dropOn = -1; list.dragDy = 0; }
                    }
                }
                Item {
                    Layout.preferredWidth: page.playWidth
                    Layout.preferredHeight: page.playWidth
                    Layout.alignment: Qt.AlignVCenter
                    visible: !page.compact
                    NowPlayingBars { anchors.centerIn: parent; visible: row.nowPlaying; color: Kirigami.Theme.highlightedTextColor }
                    Kirigami.Icon {
                        anchors.fill: parent
                        visible: !row.nowPlaying
                        source: "media-playback-start"
                        isMask: true
                        color: Kirigami.Theme.highlightColor
                    }
                }
                CoverImage {
                    Layout.preferredWidth: page.coverSize
                    Layout.preferredHeight: page.coverSize
                    Layout.alignment: Qt.AlignVCenter
                    imageKey: row.model.image || ""
                    requestSize: 120
                    fallbackIcon: "media-optical-audio"
                    NowPlayingBars {
                        anchors.centerIn: parent
                        visible: row.nowPlaying && page.compact
                        color: Kirigami.Theme.highlightedTextColor
                    }
                }
                // Track (and on a phone "artist · album" under it).
                ColumnLayout {
                    Layout.preferredWidth: page.compact ? -1 : page.trackWidth
                    Layout.fillWidth: page.compact
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: row.model.title || ""
                        elide: Text.ElideRight
                        color: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: page.compact
                        text: [row.artist, row.model.detail || ""].filter(s => s !== "").join(" · ")
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Controls.Label {
                    visible: page.compact ? true : page.showLength
                    Layout.preferredWidth: page.compact ? -1 : page.lengthWidth
                    horizontalAlignment: Text.AlignRight
                    text: row.model.trailing || ""
                    color: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                    font.features: { "tnum": 1 }
                }
                LinkText {
                    visible: !page.compact && page.showArtist
                    Layout.preferredWidth: page.colWidth
                    text: row.artist
                    href: row.artist !== "" ? "x" : ""
                    routed: false
                    baseColor: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                    onActivated: row.model.artistKey ? Router.window.openArtist(row.model.artistKey)
                                                     : Router.window.openSearch(row.artist, "")
                }
                LinkText {
                    visible: !page.compact && page.showAlbum
                    Layout.preferredWidth: page.colWidth
                    text: row.model.detail || ""
                    href: row.model.albumKey ? Router.href("album", row.model.albumKey) : ""
                    baseColor: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                }
                Controls.ToolButton {
                    Layout.preferredWidth: page.compact ? implicitWidth : page.moreWidth
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Router.window.openContextMenu("track", row.model.oid || "", {
                        context: "playlistItem", playlistItem: row.model.key || "", title: row.model.title || "",
                        subtitle: row.artist, image: row.model.image || "" })
                }
            }
        }
    }

    component HeadLabel: Controls.Label {
        property bool alignRight: false
        horizontalAlignment: alignRight ? Text.AlignRight : Text.AlignLeft
        color: Kirigami.Theme.disabledTextColor
        font: Ui.smallFont
        elide: Text.ElideRight
    }
}
