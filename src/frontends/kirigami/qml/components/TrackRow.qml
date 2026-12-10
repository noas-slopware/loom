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
    property bool showMarks: true          // Live, explicit, lyrics / LRC icons, Track pick (rows that carry those fields)
    property bool showBan: true            // the heart cycles favorite, banned, none on rows that carry `banned`
    property string subtitle               // plain line when the row has no credit data
    property string context                // Roon's opener for the track menu: "albumTrack", "tracks", "history", ...
    property var menuHint: ({})
    property bool autoMenu: true
    // Roon's selection bar: a page that offers it sets selectable; while it selects, the lead column is a tick box and
    // the row is lit when ticked. Ctrl+click ticks a row (ctrlActivated); the page decides what a click does.
    property bool selectable: false
    property bool selectMode: false
    property bool picked: false
    property bool flash: false             // a share link's track, marked for a moment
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

    // Roon's menu_track_credits: Composers, Conductors, Performers, Ensembles.
    readonly property var creditSections: [
        { title: "Composers", people: track.composedBy || [] },
        { title: "Conductors", people: track.conductedBy || [] },
        { title: "Performers", people: track.performedBy || [] },
        { title: "Ensembles", people: track.ensembles || [] }
    ].filter(x => x.people.length > 0)
    readonly property bool hasExtraCredits: (track.conductedBy || []).length + (track.librettistsBy || []).length + (track.ensembles || []).length > 0
    readonly property string placeDate: [track.location || "", track.performanceDate ? (track.performanceEndDate && track.performanceEndDate !== track.performanceDate ? track.performanceDate + " - " + track.performanceEndDate : track.performanceDate) : ""].filter(x => x !== "").join(" · ")
    // Roon's heart: favorite, then banned, then none.
    function cycleHeart() {
        const fav = !!track.favorite;
        if (showBan && track.banned === true)
            Roon.itemAction("track", track.oid, "unban");
        else if (showBan && track.banned !== undefined && fav)
            Roon.itemAction("track", track.oid, "ban");
        else
            Roon.trackAction(track.oid, fav ? "unfavorite" : "favorite");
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
    highlighted: picked || flash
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
            // Roon's title line: the marks (Live, explicit, pick, lyrics / LRC) follow the title text, not the
            // column's edge, which moves whenever ◉N shows on a row.
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    id: titleLabel
                    Layout.fillWidth: true
                    // Measured unwrapped: a wrapping label's implicitWidth follows its own width.
                    Layout.maximumWidth: Math.ceil(titleMetrics.advanceWidth) + 1
                    TextMetrics { id: titleMetrics; font: titleLabel.font; text: titleLabel.text }
                    text: root.track.title || ""
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.Wrap
                    color: root.nowPlaying ? Kirigami.Theme.linkColor : root.track.banned ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                    opacity: root.track.available === false ? 0.5 : 1
                }
                Controls.Label {
                    visible: root.showMarks && !!root.track.isLive
                    text: "Live"
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                }
                ExplicitTag { visible: root.showMarks && !!root.track.explicit }
                Kirigami.Icon {
                    visible: root.showMarks && !!root.track.isPick
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: "starred-symbolic"
                    color: Kirigami.Theme.neutralTextColor
                    Controls.ToolTip.visible: ClientOptions.tooltips && pickHover.hovered
                    Controls.ToolTip.text: "Track pick"
                    HoverHandler { id: pickHover }
                }
                Controls.ToolButton {
                    visible: root.showMarks && (!!root.track.hasLyrics || !!root.track.hasLrc) && !!root.track.oid
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.smallSpacing * 2
                    Layout.preferredHeight: Layout.preferredWidth
                    icon.name: root.track.hasLrc ? "media-playlist-repeat" : "view-media-lyrics"
                    text: root.track.hasLrc ? "Synced lyrics" : "Lyrics"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Roon.trackAction(root.track.oid, "lyrics")
                }
                Item { Layout.fillWidth: true }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.showFormat && !!root.track.format
                text: (root.track.format || "") + (root.track.kbps && String(root.track.format || "").indexOf("kbps") < 0 ? ", " + root.track.kbps + " kbps" : "")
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
            CreditLine { Layout.fillWidth: true; label: "Libretto by"; people: !root.narrow && root.showCredits ? (root.track.librettistsBy || []) : []; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            CreditLine { Layout.fillWidth: true; label: "Conducted by"; people: !root.narrow && root.showCredits ? (root.track.conductedBy || []) : []; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            CreditLine { Layout.fillWidth: true; label: "Ensembles:"; people: !root.narrow && root.showCredits ? (root.track.ensembles || []) : []; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.showCredits && root.placeDate !== ""
                text: root.placeDate
                elide: Text.ElideRight
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            LinkLine { Layout.fillWidth: true; label: "Playlists:"; kind: "playlist"; links: Roon.showPlaylistLinks ? (root.track.playlists || []) : []; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            LinkLine { Layout.fillWidth: true; label: "Tags:"; kind: "tag"; links: Roon.showTagLinks ? (root.track.tags || []) : []; font: Ui.smallFont; wrapMode: Text.NoWrap; elide: Text.ElideRight }
        }
        // A narrow row folds the credit lines into Roon's menu_track_credits.
        Controls.ToolButton {
            visible: root.narrow && root.creditSections.length > 0
            icon.name: "user"
            text: "Credits"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: creditsMenu.open()
            CreditsMenu { id: creditsMenu; sections: root.creditSections; parent: Controls.Overlay.overlay }
        }
        // Roon's ◉N: recordings of this composition (library only with "Show library counts").
        Controls.ToolButton {
            visible: root.recordingCount > 1 && !root.narrow
            icon.name: Roon.prefs.libraryCounts ? "folder-music" : "media-optical-audio"
            text: String(root.recordingCount)
            display: Controls.AbstractButton.TextBesideIcon
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: (Roon.prefs.libraryCounts ? root.recordingCount + " recordings in your library" : root.recordingCount + " recordings")
                                   + (root.track.recordings !== undefined && root.track.libraryRecordings !== undefined ? " (" + root.track.recordings + " total, " + root.track.libraryRecordings + " in your library)" : "")
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: if (root.track.workId) Router.go("work", root.track.workId)
        }
        // A row without a library track (no oid) keeps the heart's slot, so ◉N and the title edge line up with the other rows.
        Controls.ToolButton {
            visible: root.showHeart
            opacity: root.track.oid ? 1 : 0
            enabled: !!root.track.oid
            readonly property bool fav: !!root.track.favorite
            readonly property bool banned: root.showBan && root.track.banned === true
            icon.name: banned ? "dialog-cancel" : fav ? "emblem-favorite" : "emblem-favorite-symbolic"
            icon.color: banned || fav ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            text: banned ? "Remove ban" : fav ? (root.showBan && root.track.banned !== undefined ? "Ban this track" : "Remove from favorites") : "Add to favorites"
            display: Controls.AbstractButton.IconOnly
            checked: fav || banned
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.cycleHeart()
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
            spacing: Ui.textGap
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
            // Roon: the play count carries "Last played <time ago>" as a tooltip.
            HoverHandler { id: playsHover }
            Controls.ToolTip.visible: ClientOptions.tooltips && (playsHover.hovered && !!root.track.lastPlayed)
            Controls.ToolTip.text: "Last played " + (root.track.lastPlayed || "")
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        Controls.ToolButton {
            id: more
            icon.name: "overflow-menu"
            text: "More"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.openMenu()
        }
    }
}
