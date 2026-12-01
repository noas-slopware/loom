import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One track in any track list (album, playlist, tag, history, folder, search), Roon's row:
//   lead column: ▶ (or the now-playing bars while it plays), optional "disc - track" number,
//   optional thumbnail, title, optional format line (mixed-format albums), Roon's credit lines
//   (Performed by unless it is the album artist; Composed/Arranged/Lyrics by with "Show composer
//   credits" More/Always), "Playlists:" / "Tags:" link lines (Settings > Show playlist/tag links),
//   then ◉N recordings (opens the composition), heart, length, ▶plays, ⋮.
// Every name is a link (Router). A click anywhere else emits activated() (the page plays from
// here, e.g. Roon.playAlbumTrack(index, "from")). ⋮ opens the track menu (Main.openContextMenu
// "track") unless autoMenu is false, then it only emits menuRequested(anchor).
// The heart sends Roon.trackAction(oid, favorite|unfavorite) and shows track.favorite.
// track: { key, oid, title, length, plays, favorite, disc, number, format, performedBy,
//          composedBy, arrangedBy, lyricsBy, playlists, tags, recordings, libraryRecordings, workId, image }
Controls.ItemDelegate {
    id: root
    property var track: ({})
    property var albumArtists: undefined   // album page: hides "Performed by" when it is the album artist
    property bool nowPlaying: !!track.key && track.key === Roon.nowPlayingInfo.trackKey
    property bool showNumber: false        // album page: Roon.showTrackNumbers
    property bool multiDisc: false
    property bool showFormat: false        // album.mixedFormats
    property bool showImage: false         // playlists, history, search: a thumbnail
    property bool showPlays: true
    property bool showHeart: true
    property bool showCredits: true
    property string subtitle               // plain line when the row has no credit data
    property string context                // Roon's opener for the track menu: "albumTrack", "tracks", "history", ...
    property var menuHint: ({})
    property bool autoMenu: true
    // Roon's selection bar: a page that offers it sets selectable; while it selects, the lead column is a tick box and
    // the row is lit when ticked. Ctrl+click ticks a row (ctrlActivated); the page decides what a click does.
    property bool selectable: false
    property bool selectMode: false
    property bool picked: false
    signal ctrlActivated
    signal activated
    signal menuRequested(Item anchor)

    readonly property bool narrow: width < Kirigami.Units.gridUnit * 26
    readonly property var credits: showCredits ? Ui.trackCredits(track, albumArtists) : ({ performed: [], composed: [], arranged: [], lyrics: [] })
    readonly property bool hasCredits: credits.performed.length + credits.composed.length + credits.arranged.length + credits.lyrics.length > 0
    readonly property int recordingCount: (Roon.prefs.libraryCounts ? track.libraryRecordings : track.recordings) || 0

    // Everyone the row credits, for the menu's "Go to <name>" entries (Roon's artistlist).
    readonly property var credited: {
        const out = [], seen = {};
        const groups = [track.performedBy || [], track.composedBy || [], track.arrangedBy || [], track.lyricsBy || []];
        for (let g = 0; g < groups.length; g++)
            for (let i = 0; i < groups[g].length; i++) {
                const p = groups[g][i];
                if (p.oid && !seen[p.oid]) { seen[p.oid] = true; out.push({ oid: String(p.oid), name: p.name || "" }); }
            }
        return out;
    }

    function openMenu() {
        root.menuRequested(more);
        if (root.autoMenu && root.track.oid && Router.window)
            Router.window.openContextMenu("track", root.track.oid, Object.assign({
                context: root.context, credited: root.credited, title: root.track.title || "", subtitle: root.subtitle,
                image: root.track.image || "" }, root.menuHint));
    }

    // Never bound to its own implicitWidth: that is a loop inside a layout (the credit lines' implicit width follows their width).
    width: ListView.view ? ListView.view.width : (parent ? parent.width : 0)
    hoverEnabled: true
    topPadding: Kirigami.Units.smallSpacing
    bottomPadding: Kirigami.Units.smallSpacing
    highlighted: picked
    onPressed: hold.consumed = false
    onClicked: if (!hold.consumed) root.activated()
    TapHandler {
        enabled: root.selectable
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        acceptedModifiers: Qt.ControlModifier
        onTapped: { hold.consumed = true; root.ctrlActivated(); }
    }
    // Right click / long press: the same menu the ⋮ opens, at the pointer.
    ContextTrigger {
        id: hold
        menuKind: "track"
        menuOid: root.track.oid || ""
        menuEnabled: root.autoMenu
        menuHint: Object.assign({ context: root.context, credited: root.credited, title: root.track.title || "", subtitle: root.subtitle, image: root.track.image || "" }, root.menuHint)
        onRequested: (x, y) => root.menuRequested(more)
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        Item {
            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
            Layout.alignment: Qt.AlignVCenter
            NowPlayingBars { anchors.centerIn: parent; visible: root.nowPlaying && !root.selectMode }
            Controls.CheckBox {
                anchors.centerIn: parent
                visible: root.selectMode
                checked: root.picked
                focusPolicy: Qt.NoFocus
                onClicked: root.activated()
            }
            Kirigami.Icon {
                anchors.fill: parent
                visible: !root.nowPlaying && !root.selectMode
                source: "media-playback-start"
                color: Kirigami.Theme.highlightColor
                isMask: true
            }
        }
        Controls.Label {
            visible: root.showNumber && !!root.track.number
            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
            // Roon writes "disc - track" (1 - 1) when track numbers are on.
            text: (root.track.disc ? root.track.disc + " - " : (root.multiDisc ? "" : "1 - ")) + (root.track.number || "")
            color: Kirigami.Theme.disabledTextColor
            font.features: { "tnum": 1 }
        }
        CoverImage {
            visible: root.showImage
            Layout.preferredWidth: Kirigami.Units.iconSizes.large
            Layout.preferredHeight: Kirigami.Units.iconSizes.large
            imageKey: root.track.image || ""
            requestSize: 120
            fallbackIcon: "media-optical-audio"
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                text: root.track.title || ""
                elide: Text.ElideRight
                maximumLineCount: 2
                wrapMode: Text.Wrap
                color: root.nowPlaying ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.showFormat && !!root.track.format
                text: root.track.format || ""
                elide: Text.ElideRight
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: !root.hasCredits && root.subtitle !== ""
                text: root.subtitle
                elide: Text.ElideRight
                color: Kirigami.Theme.disabledTextColor
            }
            CreditLine { Layout.fillWidth: true; label: "Performed by"; people: root.credits.performed; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            CreditLine { Layout.fillWidth: true; label: "Composed by"; people: root.credits.composed; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            CreditLine { Layout.fillWidth: true; label: "Arranged by"; people: root.credits.arranged; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            CreditLine { Layout.fillWidth: true; label: "Lyrics by"; people: root.credits.lyrics; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            LinkLine { Layout.fillWidth: true; label: "Playlists:"; kind: "playlist"; links: Roon.showPlaylistLinks ? (root.track.playlists || []) : []; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            LinkLine { Layout.fillWidth: true; label: "Tags:"; kind: "tag"; links: Roon.showTagLinks ? (root.track.tags || []) : []; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
        }
        // Roon's ◉N: recordings of this composition (library only with "Show library counts").
        Controls.ToolButton {
            visible: root.recordingCount > 1 && !root.narrow
            icon.name: Roon.prefs.libraryCounts ? "folder-music" : "media-optical-audio"
            text: String(root.recordingCount)
            display: Controls.AbstractButton.TextBesideIcon
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.text: root.recordingCount + (Roon.prefs.libraryCounts ? " recordings in your library" : " recordings")
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: if (root.track.workId) Router.go("work", root.track.workId)
        }
        Controls.ToolButton {
            visible: root.showHeart && !!root.track.oid
            readonly property bool fav: !!root.track.favorite
            icon.name: fav ? "emblem-favorite" : "emblem-favorite-symbolic"
            icon.color: fav ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            text: fav ? "Remove from favorites" : "Add to favorites"
            display: Controls.AbstractButton.IconOnly
            checked: fav
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: Roon.trackAction(root.track.oid, fav ? "unfavorite" : "favorite")
        }
        Controls.Label {
            visible: !!root.track.length
            Layout.minimumWidth: Kirigami.Units.gridUnit * 2.5
            horizontalAlignment: Text.AlignRight
            text: Ui.formatTime(root.track.length)
            color: Kirigami.Theme.disabledTextColor
            font.features: { "tnum": 1 }
        }
        // Roon shows ▶0 too, so the column never collapses.
        RowLayout {
            visible: root.showPlays && !root.narrow && root.track.plays !== undefined
            Layout.minimumWidth: Kirigami.Units.gridUnit * 2.5
            spacing: 2
            Kirigami.Icon {
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                source: "media-playback-start"
                color: Kirigami.Theme.disabledTextColor
                isMask: true
            }
            Controls.Label {
                text: root.track.plays || 0
                color: Kirigami.Theme.disabledTextColor
                font.features: { "tnum": 1 }
            }
        }
        Controls.ToolButton {
            id: more
            icon.name: "overflow-menu"
            text: "More"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.openMenu()
        }
    }
}
