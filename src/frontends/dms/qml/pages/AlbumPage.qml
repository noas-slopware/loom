import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Album page: Roon's content (play, radio, library actions, tracks with per-track
// actions) in an M3E hero card plus an expressive segmented track list.
DFlickable {
    id: root
    readonly property var album: Roon.album
    // The format alone (albumRow's formatName; the grid's format line follows the album-display prefs).
    readonly property string formatName: album.formatName !== undefined ? album.formatName : (album.format || "")
    signal openArtist(string key)
    signal openGenre(string name)
    signal openPlaylist(string oid)
    signal openTag(string oid)
    signal openAlbum(string key)
    signal openWork(string key)
    property string tab: "tracks"
    // Track toolbar (Roon: Focus, All discs, heart filter, Filter) and the Credits tab's "N tracks" link.
    property string trackFilter: ""
    property bool onlyFavorites: false
    property int discFilter: 0
    property var creditFilter: null          // {key, name}: only that person's tracks
    // Highlight entry point (Main.openAlbumAt): track oids or track keys to mark and scroll to, as Roon does with
    // highlight_track_id / highlight_performance_id (a recording's album link, a share link, the queue's cover).
    property var highlight: []
    function isHighlighted(t) { const h = Array.prototype.slice.call(highlight || []); return h.length > 0 && (h.indexOf(String(t.oid || "")) >= 0 || h.indexOf(String(t.key || "")) >= 0); }
    property bool highlightScrolled: false
    onHighlightChanged: highlightScrolled = false
    property var picked: ({})                // Versions tab selection: album oid -> true
    // Roon's selection bar on the track list: "Select" ticks tracks (a click picks instead of playing); the bar is loomd's
    // `selectionBar` for the `album` surface (count, play, ⋯; no Select all menu: it is not a browser).
    readonly property alias sel: trackSel
    readonly property bool selecting: trackSel.active
    SelectionState {
        id: trackSel
        surface: "album"; kind: "track"; context: "albumTrack"
        loadedRows: function () { return root.shownTracks.filter(t => !!t.oid).map(t => ({ key: String(t.oid), row: { oid: String(t.oid) } })); }
    }
    function pickTrack(t) { const o = String(t.oid || ""); if (o !== "") trackSel.toggle(o, { oid: o }); }
    function closeSelection() { trackSel.close(); }
    function shotCopyEdits() { copyEdits.get().begin(root.album, (root.album.versions || []).filter(v => v.library)); }
    function shotDocuments() { albumDocs.get().openWith(root.album.documents || []); }
    function shotPick(n) { trackSel.begin(); for (let i = 0; i < n && i < root.shownTracks.length; i++) root.pickTrack(root.shownTracks[i]); }
    Shortcut { sequence: "Ctrl+A"; enabled: root.selecting && root.visible; onActivated: trackSel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: trackSel.selectNone() }
    readonly property int pickedCount: Object.keys(picked).length
    function personIn(t, key) {
        for (const k in t) {
            const v = t[k];
            if (k === "playlists" || k === "tags" || !Ui.isList(v) || v.length === 0 || typeof v[0] !== "object" || v[0] === null || v[0].key === undefined)
                continue;
            for (const p of v)
                if (String(p.key) === String(key))
                    return true;
        }
        return false;
    }
    // The track rows that pass the toolbar (each keeps its place in the album as _i, which Play uses).
    readonly property var shownTracks: {
        const all = root.album.tracks || [], q = root.trackFilter.trim().toLowerCase(), out = [];
        for (let i = 0; i < all.length; i++) {
            const t = all[i];
            if (root.onlyFavorites && !t.favorite) continue;
            if (root.discFilter > 0 && (t.disc || 1) !== root.discFilter) continue;
            if (root.creditFilter && !root.personIn(t, root.creditFilter.key)) continue;
            if (q !== "" && ((t.title || "") + " " + (t.artist || "")).toLowerCase().indexOf(q) < 0) continue;
            out.push(Object.assign({}, t, { _i: i }));
        }
        return out;
    }
    readonly property bool hiddenAlbum: !!album.hidden
    onAlbumChanged: {
        if (album.key !== undefined && album.key !== _shownKey) { _shownKey = album.key; trackFilter = ""; onlyFavorites = false; discFilter = 0; creditFilter = null; _openFocus = ""; picked = ({}); trackSel.close(); }
        // Opened from a guest's artist page: it starts with a Focus on them, once ("View complete album" and other choices stay).
        const guest = album.openFocus || {}, want = String(guest.key || "");
        if (want !== _openFocus) { _openFocus = want; creditFilter = want !== "" ? { key: want, name: guest.name || "" } : null; }
    }
    property var _shownKey: undefined
    property string _openFocus: ""
    function lengthText(secs) {
        const h = Math.floor(secs / 3600), m = Math.round((secs % 3600) / 60);
        return h > 0 ? h + " hr " + m + " min" : m + " min";
    }
    // Which credit lines a track shows, as Roon decides it with "Show composer credits":
    // Performed by only when the performers aren't the album artist; Lyrics by left out when
    // the lyricists are the composers; Less/Default = Performed by only, More/Always = every line.
    function sameKeys(a, b) {
        const x = (a || []).map(p => p.key).sort().join(","), y = (b || []).map(p => p.key).sort().join(",");
        return x === y;
    }
    function credits(t) {
        const level = Roon.composerCredits;
        const performed = sameKeys(t.performedBy, root.album.artists) ? [] : (t.performedBy || []);
        const composed = t.composedBy || [];
        const lyrics = sameKeys(t.lyricsBy, composed) ? [] : (t.lyricsBy || []);
        // Lab matrix (2026-11-26, Kessoku Band + a compilation): Less and Default show only "Performed by"
        // (only when it isn't the album artist); More and Always show every line.
        if (level === "less" || level === "default")
            return { performed: performed, composed: [], arranged: [], lyrics: [] };
        return { performed: performed, composed: composed, arranged: t.arrangedBy || [], lyrics: lyrics };
    }
    signal trackMenu(string oid, var anchorItem, var hint)
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    signal showImages
    // A track row's menu (Roon's albumTrack opener): the credits the row shows are what its "Go to <name>" entries name.
    function trackHint(t) {
        const seen = {}, credited = [];
        for (const list of [t.performedBy || [], t.composedBy || []])
            for (const p of list) {
                const id = String(p.oid || p.key || p.name);
                if (p.oid && !seen[id]) { seen[id] = true; credited.push({ oid: String(p.oid), name: p.name, key: String(p.key || "") }); }
            }
        return { context: "albumTrack", title: t.title || "", credited: credited };
    }
    // Roon's menu_track_credits: sections Composers, Conductors, Performers, Ensembles, each a list of names; a tap goes to the artist.
    function creditItems(t) {
        const seen = {}, out = [];
        const groups = [["Composers", "composedBy"], ["Conductors", "conductedBy"], ["Performers", "performedBy"], ["Ensembles", "ensembles"]];
        for (const g of groups) {
            const ppl = [];
            for (const p of ((t || {})[g[1]] || []))
                if (p && (p.key || p.oid) && !seen[g[1] + (p.key || p.oid)]) { seen[g[1] + (p.key || p.oid)] = true; ppl.push(p); }
            if (ppl.length) {
                out.push({ header: true, text: g[0] });
                for (const p of ppl) out.push({ text: p.name, icon: "person", action: String(p.key || "") + "\u0001" + String(p.oid || "") });
            }
        }
        return out;
    }
    ActionMenu {
        id: creditsMenu
        property var track: null
        items: root.creditItems(track)
        onTriggered: a => { const i = a.indexOf("\u0001"); Window.window.openArtist(a.slice(0, i), a.slice(i + 1)); }
    }
    readonly property real margin: Style.spacingXL

    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingL

        // Roon's load states: "Loading album...", not found, network error, deleted (album.statusText).
        Column {
            visible: !!root.album.status && root.album.status !== "Loaded"
            width: parent.width
            spacing: Style.spacingM
            topPadding: (Style.spacingXL + Style.spacingS)
            DLoadingIndicator { visible: root.album.status === "InProgress"; running: visible; anchors.horizontalCenter: parent.horizontalCenter }
            LineText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.album.statusText || (root.album.status === "Deleted" ? "This album has been deleted." : "")
                font.pixelSize: Style.fontSizeLarge
                color: root.album.status === "InProgress" ? Style.onSurfaceVariant : Style.error
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
        }
        Rectangle {
            id: hero
            visible: !root.album.status || root.album.status === "Loaded" || root.album.status === "InProgress"
            width: parent.width
            // dux-music's detail hero: the cover, the text beside it in its middle, taller text growing down. Compact
            // windows put the text under the cover.
            height: Ui.compact ? cover.height + Style.spacingL + heroText.height : Math.max(cover.height, heroText.height)
            color: "transparent"

            CoverArt {
                id: cover
                width: Ui.compact ? Math.min(Ui.heroCover, hero.width) : Math.min(Ui.heroCover, hero.width / 3)
                height: width
                imageKey: root.album.image || ""
                requestSize: 600
                radius: Style.cornerRadiusL
            }
            // The cover opens the album's images (Roon's gallery, with "Set as album cover").
            MouseArea {
                x: cover.x; y: cover.y; width: cover.width; height: cover.height
                cursorShape: Qt.PointingHandCursor
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: "Album images"
                onClicked: root.showImages()
                Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.showImages(); ev.accepted = true; } }
            }
            // Roon's "1 PDF" / "N PDFs" and its documents picker (shell/DocumentPicker.qml; group A, SH-90).
            DocumentPicker { id: docPicker; x: cover.x + Style.spacingS; y: cover.y + cover.height - height - Style.spacingS; documents: root.album.documents || [] }
            Column {
                id: heroText
                x: Ui.compact ? 0 : cover.width + Style.spacingXL
                width: hero.width - x
                y: Ui.compact ? cover.height + Style.spacingL : Math.max(0, (cover.height - height) / 2)
                spacing: Style.spacingS
                // Roon puts the release date above the title.
                LineText {
                    width: parent.width
                    visible: text !== ""
                    text: root.album.date || ""
                    font.pixelSize: Style.fontSizeSmall
                    font.weight: Style.fontWeightMedium
                    color: Style.primary
                }
                LineText {
                    id: albumTitle
                    width: parent.width
                    text: root.album.title || ""
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.titleSize
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    maximumLineCount: Ui.compact ? 3 : 2
                    elide: Text.ElideRight
                    // Roon copies the title on a long press (right-click on a desktop): "Copied to clipboard".
                    ContextTap { onRequested: { titleClip.copy(root.album.title || ""); Roon.message("Copied to clipboard"); } }
                    ClipboardHelper { id: titleClip }
                }
                // Roon's flags: "Unidentified" (opens the album editor) and "Duplicate".
                Row {
                    spacing: Style.spacingM
                    visible: root.album.identified === false || !!root.album.isDuplicate
                    LinkText { visible: root.album.identified === false; text: "Unidentified"; color: Style.error; onActivated: Ui.editRequested("album", root.album.oid || "") }
                    LineText { visible: !!root.album.isDuplicate; text: "Duplicate"; color: Style.onSurfaceVariant }
                }
                // "N Images" (the gallery) and "1 PDF" / "N PDFs" (the document picker).
                Row {
                    spacing: Style.spacingL
                    visible: root.album.available !== false && ((root.album.imageCount || 0) > 0 || (root.album.documents || []).length > 0)
                    LinkText { visible: (root.album.imageCount || 0) > 0; text: root.album.imageCount === 1 ? "1 Image" : (root.album.imageCount || 0) + " Images"; color: Style.primary; onActivated: root.showImages() }
                    LinkText { readonly property int n: (root.album.documents || []).length; visible: n > 0; text: n === 1 ? "1 PDF" : n + " PDFs"; color: Style.primary; onActivated: albumDocs.get().openWith(root.album.documents) }
                }
                // The album artist(s), each a link to their page.
                CreditLine {
                    width: parent.width
                    people: (root.album.artists || []).slice(0, 3)
                    fontSize: Style.fontSizeLarge
                    nameColor: Style.onSurfaceVariant
                    onOpenArtist: key => root.openArtist(key)
                }
                // More than three: Roon's artist chooser (album_performers_menu).
                LinkText {
                    visible: (root.album.artists || []).length > 3
                    text: "+ " + ((root.album.artists || []).length - 3) + " more"
                    color: Style.primary
                    onActivated: performersMenu.get().open()
                }
                LineText { width: parent.width; visible: !(root.album.artists || []).length; text: root.album.artist || ""; font.pixelSize: Style.fontSizeXLarge; color: Style.primary }
                // The album type is a plain label (it does nothing), then the genres as chips
                // (each opens its genre page): only things you can press look like chips.
                Flow {
                    id: chipRow
                    width: parent.width
                    spacing: Style.spacingS
                    visible: !!root.album.typeName || (root.album.genres || []).length > 0
                    LineText {
                        visible: !!root.album.typeName
                        height: 32
                        text: root.album.typeName || ""
                        font.weight: Style.fontWeightMedium
                        color: Style.onSurfaceVariant
                        rightPadding: (root.album.genres || []).length ? Style.spacingXS : 0
                    }
                    LineText {
                        visible: root.hiddenAlbum
                        height: 32
                        text: "Hidden"
                        font.weight: Style.fontWeightMedium
                        color: Style.error
                        rightPadding: Style.spacingXS
                    }
                    Repeater {
                        model: root.album.genres || []
                        delegate: LoomChip { required property string modelData; text: modelData; onClicked: root.openGenre(modelData) }
                    }
                    // The album's tags (album.tags [{key, oid, name}]): each opens its tag page.
                    Repeater {
                        model: root.album.tags || []
                        delegate: LoomChip { required property var modelData; text: modelData.name || ""; onClicked: Window.window.openTag(modelData.key) }
                    }
                }
                // Roon's "Rating" (this profile's, half stars) and the album Pick.
                Flow {
                    width: parent.width
                    spacing: Style.spacingM
                    visible: !!root.album.oid
                    LineText { height: stars.height; verticalAlignment: Text.AlignVCenter; text: "Rating"; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant }
                    // The stars (hers, else the editorial one) open Roon's rating menu (menu_albumdetails_rating).
                    StarRating {
                        id: stars
                        editable: false
                        value: root.album.profileRating > 0 ? root.album.profileRating : (root.album.rating !== undefined ? root.album.rating : -1)
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: ratingMenu.get().open() }
                    }
                    LoomButton {
                        visible: root.album.profileRating > 0
                        variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Clear"
                        onClicked: Roon.muse("albumRating", { oid: root.album.oid, clear: true })
                    }
                    LoomChip {
                        text: "Pick"
                        iconName: "workspace_premium"
                        selected: !!root.album.isPick
                        onClicked: Roon.muse("albumPick", { oid: root.album.oid, on: !root.album.isPick })
                    }
                }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    topPadding: Style.spacingS
                    LoomSplitButton {
                        // Settings > Play actions, "Albums" (radio is its own button here).
                        readonly property var spec: Ui.playButton("albums", ["radio"])
                        visible: !spec.empty
                        text: spec.text
                        iconName: spec.icon
                        hasMenu: spec.hasMenu
                        menuItems: spec.menu
                        onClicked: Roon.playAlbum(root.album.key, spec.first)
                        onMenuTriggered: a => Roon.playAlbum(root.album.key, a)
                    }
                    LoomButton { variant: "tonal"; iconName: "radio"; text: "Start radio"; onClicked: Roon.playAlbum(root.album.key, "radio") }
                    // Roon's "Add to Library": streaming albums not in the library yet (not Local, not a show).
                    LoomButton {
                        visible: !root.album.inLibrary && root.album.source !== "local" && !root.album.isShow && !root.album.banned && !!root.album.key
                        variant: "tonal"; iconName: "library_add"; text: "Add to Library"
                        onClicked: Roon.albumAction("addLibrary")
                    }
                    Row {
                        spacing: 2
                        // The heart cycles favorite -> banned -> none on streaming albums (Roon's global bans).
                        LoomIconButton {
                            readonly property bool bans: root.album.source !== "local"
                            iconName: root.album.banned ? "heart_broken" : "favorite"
                            variant: root.album.favorite || root.album.banned ? "filled" : "tonal"
                            tooltipText: root.album.banned ? "Banned" : root.album.favorite ? "Favorite" : "Not a favorite"
                            onClicked: Roon.albumAction(root.album.banned ? "unban" : root.album.favorite ? (bans ? "ban" : "unfavorite") : "favorite")
                        }
                        LoomIconButton {
                            iconName: "schedule"
                            variant: root.album.listenLater ? "filled" : "tonal"
                            tooltipText: root.album.listenLater ? "Remove from listen later" : "Add to listen later"
                            onClicked: Roon.albumAction(root.album.listenLater ? "removeListenLater" : "listenLater")
                        }
                        ArcDownloadButton { type: "album"; itemId: String(root.album.oid || root.album.key || ""); downloadable: !!root.album.downloadable }
                        LoomIconButton {
                            id: tagsButton
                            iconName: "sell"
                            variant: "tonal"
                            tooltipText: "Tags"
                            onClicked: {
                                const p = tagsButton.mapToItem(root, 0, tagsButton.height + Style.spacingXS);
                                tagPicker.get().x = p.x;
                                tagPicker.get().y = p.y;
                                tagPicker.get().open();
                            }
                        }
                        LoomIconButton {
                            id: albumMore
                            iconName: "more_horiz"
                            variant: "tonal"
                            tooltipText: "More"
                            onClicked: root.itemMenu("album", "", albumMore, { context: "albumPage", play: false, title: root.album.title, subtitle: root.album.artist,
                                                                                image: root.album.image, artists: root.album.artists || [], albumKey: root.album.key, hidden: root.hiddenAlbum })
                        }
                    }
                }
            }
        }

        // Review + facts (Roon: review left, Length / Format / Dynamic range / Added right).
        // Roon's "View complete album on TIDAL / Qobuz / KKBOX" for a library album missing tracks.
        Repeater {
            model: root.album.missingTracks ? (root.album.completeAlbum || []) : []
            delegate: ListRow {
                required property var modelData
                width: col.width
                height: 64
                first: true; last: true
                onClicked: Roon.muse("openStreamingAlbum", { service: modelData.service, id: modelData.id })
                Row {
                    anchors.fill: parent
                    spacing: Style.spacingM
                    CoverArt { width: 44; height: 44; imageKey: root.album.image || ""; radius: Style.cornerRadiusS; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { text: root.album.title || ""; font.weight: Style.fontWeightMedium }
                        LineText { text: modelData.text || ""; color: Style.primary }
                    }
                }
            }
        }
        // Review + facts (Roon's albummetadata: Length, Type, Format, Dynamic range, Version, Released, Recorded, Added).
        AlbumFacts { id: albumFacts }
        Lazy { id: albumDocs; DocumentDialog {} }
        Lazy { id: copyEdits; CopyEditsDialog {} }
        // dialog_disc_cover: the disc's image on black, a tap shows it full screen (dialog_album_fullscreen).
        Lazy {
            id: discCover
            LoomDialog {
                id: discCover
                property string image: ""
                function openWith(k) { image = k || ""; open(); }
                dialogWidth: 560
                background: Rectangle { color: "#E6000000"; radius: Style.cornerRadiusXL }
                CoverArt {
                    width: parent.width; height: width
                    imageKey: discCover.image
                    requestSize: 1000
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { discCover.close(); fullImage.get().openWith(discCover.image); } }
                }
                buttons: [ LoomIconButton { iconName: "close"; iconColor: "white"; tooltipText: "Close"; onClicked: discCover.close() } ]
            }
        }
        Lazy {
            id: fullImage
            Popup {
                id: fullImage
                property string image: ""
                function openWith(k) { image = k || ""; open(); }
                parent: Overlay.overlay
                anchors.centerIn: Overlay.overlay
                width: Overlay.overlay ? Overlay.overlay.width : 800
                height: Overlay.overlay ? Overlay.overlay.height : 600
                modal: true
                padding: 0
                background: Rectangle { color: "black" }
                CoverArt { anchors.centerIn: parent; width: Math.min(parent.width, parent.height) - Style.spacingXL * 2; height: width; imageKey: fullImage.image; requestSize: 1600; radius: 0 }
                LoomIconButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Style.spacingL; iconName: "close"; iconColor: "white"; tooltipText: "Close"; onClicked: fullImage.close() }
            }
        }
        // dialog_disc_versions: "Other versions" of a disc's own album, by quality.
        Lazy {
            id: discVersions
            LoomDialog {
                id: discVersions
                readonly property var dv: root.album.discVersions || ({})
                heading: dv.title || "Other versions"
                dialogWidth: 460
                onClosed: Roon.muse("discVersionsClear")
                DLoadingIndicator { visible: !!discVersions.dv.loading; running: visible; anchors.horizontalCenter: parent.horizontalCenter }
                LineText { visible: discVersions.dv.status === "notfound"; text: "This album was not found."; color: Style.error }
                Repeater {
                    model: discVersions.dv.rows || []
                    delegate: ListRow {
                        required property var modelData
                        width: parent.width
                        height: 64
                        onClicked: { discVersions.close(); root.openAlbum(modelData.key || modelData.albumKey || ""); }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            LineText { width: parent.width; text: modelData.version || modelData.title || ""; font.weight: Style.fontWeightMedium }
                            LineText {
                                width: parent.width
                                text: [modelData.tracksText || "", modelData.formatText || modelData.format || "", modelData.isLocal ? "Library" : "", modelData.onTidal ? "TIDAL" : "", modelData.onQobuz ? "Qobuz" : "", modelData.onKkbox ? "KKBOX" : ""].filter(x => !!x).join(" · ")
                                color: Style.onSurfaceVariant
                                font.pixelSize: Style.fontSizeSmall
                            }
                        }
                    }
                }
                buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: discVersions.close() } ]
            }
        }
        EditorialCard {
            onOpenAlbum: key => root.openAlbum(key)
            visible: filled && (!Ui.compact || root.tab === "info")
            width: parent.width
            texts: root.album.reviews || []
            onOpenArtist: key => root.openArtist(key)
            facts: albumFacts.facts(root.album).filter(f => f.label !== "Duplicate").concat(
                       [["Editorial rating", root.album.rating > 0 ? "\u2605".repeat(Math.round(root.album.rating / 2)) : ""]].filter(x => !!x[1]).map(x => ({ label: x[0], value: x[1] })))
        }
        // "Mentioned in this review": the albums and artists the review links to.
        Column {
            readonly property var firstReview: (root.album.reviews || [])[0]
            readonly property var mentions: firstReview ? (firstReview.mentions || []) : []
            visible: mentions.length > 0
            width: parent.width
            spacing: Style.spacingS
            LineText { text: "Mentioned in this review"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: parent.parent.mentions
                    delegate: LoomChip {
                        required property var modelData
                        iconName: modelData.kind === "album" ? "album" : "person"
                        text: modelData.name
                        onClicked: modelData.kind === "album" ? root.openAlbum(modelData.key) : root.openArtist(modelData.key)
                    }
                }
            }
        }

        // M3 primary tabs: Tracks / Credits / Versions (Roon's TRACKS | CREDITS | VERSIONS).
        // Start-aligned, so Versions arriving later appends on the right and nothing moves.
        Item {
            width: parent.width
            height: 48
            Row {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                Repeater {
                    model: [{ id: "tracks", text: "Tracks" }].concat(Ui.compact ? [{ id: "info", text: "Info" }] : []).concat([{ id: "credits", text: "Credits" }]).concat(
                               (root.album.versions || []).length > 1 ? [{ id: "versions", text: "Versions" }] : [])
                    delegate: Item {
                        id: tab
                        required property var modelData
                        readonly property bool on: root.tab === modelData.id
                        width: Math.max(120, label.implicitWidth + Style.spacingXL * 2)
                        height: 48
                        LineText {
                            id: label
                            anchors.centerIn: parent
                            text: tab.modelData.text
                            font.weight: Style.fontWeightMedium
                            color: tab.on ? Style.primary : Style.onSurfaceVariant
                        }
                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: label.implicitWidth
                            height: 3
                            topLeftRadius: 3; topRightRadius: 3
                            color: Style.primary
                            visible: tab.on
                        }
                        StateLayer { id: ta; cornerRadius: 0; anchors.fill: parent; onClicked: root.tab = tab.modelData.id }
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.outlineVariant }
        }

        // Versions: library copies first, then streaming ones (Roon's VERSIONS tab). Library rows
        // can be ticked and grouped; a grouped row's menu makes it primary or takes it out of the group.
        Column {
            visible: root.tab === "versions"
            width: parent.width
            spacing: Style.spacingS
            readonly property var libraryRows: (root.album.versions || []).filter(v => v.library)
            Column {
                visible: parent.libraryRows.length > 1
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Group alternate versions"; font.weight: Style.fontWeightMedium }
                LineText {
                    width: parent.width
                    text: "Groups multiple versions of the same album so they appear as a single cover in Loom. You can still access every version of the album by clicking Other versions of this album."
                    color: Style.onSurfaceVariant
                    font.pixelSize: Style.fontSizeSmall
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                Row {
                    spacing: Style.spacingS
                    topPadding: Style.spacingS
                    LoomButton {
                        variant: "tonal"; buttonHeight: Style.buttonHeightS; iconName: "join"
                        text: "Group selected versions"
                        enabled: root.pickedCount >= 2
                        onClicked: { Roon.muse("versionsGroup", { oids: Object.keys(root.picked) }); root.picked = ({}); }
                    }
                    LoomButton {
                        variant: "text"; buttonHeight: Style.buttonHeightS
                        text: "Group all"
                        onClicked: { Roon.muse("versionsGroup", { oids: parent.parent.parent.libraryRows.map(v => v.oid) }); root.picked = ({}); }
                    }
                }
            }
            // For the open album when it is one of them; the dialog lists the others.
            LoomButton {
                visible: Roon.coreFeatures.copyAlbumEdits === true && parent.libraryRows.length > 1 && parent.libraryRows.some(v => v.current)
                variant: "tonal"; buttonHeight: Style.buttonHeightS; iconName: "content_copy"
                text: "Copy edits to another version"
                onClicked: copyEdits.get().begin(root.album, parent.libraryRows)
            }
            Repeater {
                model: [{ label: "In your library", lib: true }, { label: "Streaming", lib: false }]
                delegate: Column {
                    id: vgroup
                    required property var modelData
                    readonly property var rows: (root.album.versions || []).filter(v => v.library === modelData.lib)
                    visible: rows.length > 0
                    width: parent.width
                    spacing: 2
                    LineText {
                        text: vgroup.modelData.label + " · " + vgroup.rows.length
                        topPadding: Style.spacingM; bottomPadding: Style.spacingXS
                        font.weight: Style.fontWeightMedium
                        color: Style.onSurfaceVariant
                    }
                    Repeater {
                        model: vgroup.rows
                        delegate: ListRow {
                            id: vrow
                            required property var modelData
                            required property int index
                            width: parent.width; height: Math.max(72, (Ui.compact ? vtext.implicitHeight : Math.max(vtext.implicitHeight, vmeta.implicitHeight)) + Style.spacingM * 2)
                            readonly property string statusText: modelData.current ? "Currently viewing" : (modelData.tracks ? modelData.tracks + " tracks" : "")
                            readonly property string storageText: (modelData.storageLocations || []).length > 0 ? "Storage location: " + modelData.storageLocations.join(", ") : ""
                            first: index === 0; last: index === vgroup.rows.length - 1
                            selected: !!modelData.current
                            onClicked: if (!modelData.current) root.openAlbum(modelData.key)
                            menuKind: "album"; menuOid: modelData.oid || ""
                            menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key })
                            DCheck {
                                id: vcheck
                                visible: vgroup.modelData.lib
                                width: vgroup.modelData.lib ? 40 : 0
                                anchors.verticalCenter: parent.verticalCenter
                                checked: !!root.picked[vrow.modelData.oid]
                                onToggled: on => { const p = Object.assign({}, root.picked); if (on) p[vrow.modelData.oid] = true; else delete p[vrow.modelData.oid]; root.picked = p; }
                                Accessible.name: "Select " + vrow.modelData.title
                            }
                            CoverArt { id: vcov; x: vcheck.width; width: 52; height: 52; anchors.verticalCenter: parent.verticalCenter; imageKey: vrow.modelData.image || ""; requestSize: 120; radius: Style.cornerRadiusS }
                            // Phone: one column, the title line with the facts stacked under it (the side column
                            // would leave the title a few pixels in a 320 px row).
                            Column {
                                id: vtext
                                anchors.left: vcov.right; anchors.leftMargin: Style.spacingM
                                anchors.right: Ui.compact ? vmore.left : vmeta.left; anchors.rightMargin: Ui.compact ? Style.spacingXS : Style.spacingM
                                anchors.verticalCenter: parent.verticalCenter
                                Row {
                                    width: parent.width
                                    spacing: Style.spacingXS
                                    // Round 3: `primary` marks the version of the group that is not a duplicate of another (inferred by loomd).
                                    DIcon { visible: !!vrow.modelData.primary; anchors.verticalCenter: parent.verticalCenter; name: "star"; size: Style.iconSizeSmall; filled: true; color: Style.primary }
                                    LineText { width: parent.width - (vrow.modelData.primary ? Style.iconSizeSmall + Style.spacingXS : 0); text: vrow.modelData.title; font.weight: Style.fontWeightMedium; elide: Text.ElideRight }
                                }
                                LineText { width: parent.width; text: [vrow.modelData.artist || "", vrow.modelData.primary ? "Primary version" : "", vrow.modelData.grouped ? "Grouped" : ""].filter(x => x !== "").join(" · "); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                LineText { visible: Ui.compact && text !== ""; width: parent.width; text: vrow.statusText; color: vrow.modelData.current ? Style.primary : Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                LineText {
                                    visible: Ui.compact && text !== ""
                                    width: parent.width
                                    wrapMode: Text.Wrap; maximumLineCount: 2
                                    text: [vrow.modelData.formatText || vrow.modelData.format || "", vrow.modelData.dynamicRange ? "Dynamic range " + vrow.modelData.dynamicRange : "", vrow.storageText].filter(x => x !== "").join(" · ")
                                    color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall
                                }
                                LoomButton {
                                    visible: Ui.compact && !!vrow.modelData.canAddToLibrary
                                    x: -Style.spacingM
                                    variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "library_add"; text: "Add to library"
                                    onClicked: Roon.itemAction("album", vrow.modelData.oid, "addLibrary")
                                }
                            }
                            Column {
                                id: vmeta
                                visible: !Ui.compact
                                anchors.right: vmore.left
                                anchors.rightMargin: Style.spacingS
                                anchors.verticalCenter: parent.verticalCenter
                                readonly property real cap: Math.max(120, vrow.width * 0.4)   // a long storage location elides instead of running under the cover
                                LineText { anchors.right: parent.right; width: Math.min(implicitWidth, vmeta.cap); elide: Text.ElideRight; text: vrow.statusText; color: vrow.modelData.current ? Style.primary : Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                LineText { anchors.right: parent.right; width: Math.min(implicitWidth, vmeta.cap); elide: Text.ElideRight; text: vrow.modelData.formatText || vrow.modelData.format || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                LineText { anchors.right: parent.right; width: Math.min(implicitWidth, vmeta.cap); elide: Text.ElideRight; visible: !!vrow.modelData.dynamicRange; text: "Dynamic range " + (vrow.modelData.dynamicRange || ""); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                LineText { anchors.right: parent.right; width: Math.min(implicitWidth, vmeta.cap); elide: Text.ElideRight; visible: vrow.storageText !== ""; text: vrow.storageText; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                LoomButton {
                                    anchors.right: parent.right
                                    visible: !!vrow.modelData.canAddToLibrary
                                    variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "library_add"; text: "Add to library"
                                    onClicked: Roon.itemAction("album", vrow.modelData.oid, "addLibrary")
                                }
                            }
                            LoomIconButton {
                                id: vmore
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: "more_horiz"; tooltipText: "More"
                                onClicked: {
                                    versionMenu.version = vrow.modelData;
                                    versionMenu.parent = vmore;
                                    versionMenu.y = vmore.height;
                                    versionMenu.x = vmore.width - versionMenu.width;
                                    versionMenu.open();
                                }
                            }
                        }
                    }
                }
            }
        }
        ActionMenu {
            id: versionMenu
            property var version: ({})
            // Roon's row menu: Make primary / Remove from group, only for versions grouped with this album.
            items: [{ text: "Make primary", icon: "star", action: "primary", enabled: !!versionMenu.version.grouped },
                    { text: "Remove from group", icon: "link_off", action: "remove", enabled: !!versionMenu.version.grouped },
                    { text: "Open album", icon: "album", action: "open", enabled: !versionMenu.version.current }]
            onTriggered: a => {
                close();
                if (a === "primary") Roon.muse("versionsMakePrimary", { oid: versionMenu.version.oid });
                else if (a === "remove") Roon.muse("versionsRemove", { oid: versionMenu.version.oid });
                else if (a === "open") root.openAlbum(versionMenu.version.key);
            }
        }

        // Credits: everyone on the album, their roles and how many tracks. Each person is one
        // tile that opens their page (state layer + pointing hand on the whole tile); the grid
        // spreads its columns over the full width, and every tile keeps two lines for the role
        // so names, roles and track counts stay on common lines across a row.
        // Roon's "Credits & roles" filter and the "Release information" rows (Country, Product, Catalog, Label).
        property string creditQuery: ""
        LoomTextField {
            visible: root.tab === "credits" && (root.album.credited || []).length > 0
            width: Math.min(320, parent.width)
            placeholderText: "Credits & roles"
            onEdited: col.creditQuery = text.trim().toLowerCase()
        }
        Column {
            visible: root.tab === "credits"
            width: parent.width
            spacing: 2
            readonly property var rows: [...(root.album.labels || []).map((l, i) => [i === 0 ? "Label" : "", l, l]), ["Country", root.album.country || ""],
                                         ["Product", root.album.productCode || ""], ["Catalog", root.album.catalogNumber || ""]].filter(r => r[1] !== "")
            LineText { visible: parent.rows.length > 0; text: "Release information"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            Repeater {
                model: parent.rows
                delegate: Row {
                    required property var modelData
                    spacing: Style.spacingL
                    LineText { width: 100; text: modelData[0]; color: Style.onSurfaceVariant }
                    LinkText { text: modelData[1]; linkEnabled: modelData.length > 2; color: linkEnabled ? Style.primary : Style.onSurface; onActivated: Window.window.openLabel(modelData[2]) }
                }
            }
        }
        property bool creditsOpen: false
        LoomButton {
            visible: root.tab === "credits" && (root.album.credited || []).length > creditGrid.columns
            variant: "text"; buttonHeight: Style.buttonHeightXS
            text: col.creditsOpen ? "Show less" : "Show more"
            onClicked: col.creditsOpen = !col.creditsOpen
        }
        Grid {
            id: creditGrid
            visible: root.tab === "credits" && (root.album.credited || []).length > 0
            width: parent.width
            readonly property real minTile: 150 + Style.spacingL * 2
            columns: Math.max(1, Math.floor((width + columnSpacing) / (minTile + columnSpacing)))
            readonly property real tile: (width - columnSpacing * (columns - 1)) / columns
            columnSpacing: Style.spacingS
            rowSpacing: Style.spacingS
            Repeater {
                model: (root.album.credited || []).filter(p => col.creditQuery === "" || ((p.name || "") + " " + (p.role || "")).toLowerCase().indexOf(col.creditQuery) >= 0)
                       .slice(0, col.creditsOpen ? 100000 : creditGrid.columns)
                delegate: Rectangle {
                    id: person
                    required property var modelData
                    width: creditGrid.tile
                    height: personCol.height + Style.spacingL * 2
                    radius: Style.cornerRadiusL
                    color: "transparent"
                    Column {
                        id: personCol
                        y: Style.spacingL
                        x: Style.spacingL
                        width: parent.width - Style.spacingL * 2
                        spacing: 2
                        CoverArt {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 150; height: 150
                            circle: true
                            imageKey: person.modelData.image || ""
                            placeholderText: Ui.initials(person.modelData.name)
                            requestSize: 300
                        }
                        Item { width: 1; height: Style.spacingXS }
                        LineText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: person.modelData.name; font.weight: Style.fontWeightMedium }
                        LineText {
                            width: parent.width
                            height: roleMetrics.height * 2
                            verticalAlignment: Text.AlignTop
                            horizontalAlignment: Text.AlignHCenter
                            text: person.modelData.role || ""
                            color: Style.onSurfaceVariant
                            font.pixelSize: Style.fontSizeSmall
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            lineHeightMode: Text.FixedHeight
                            lineHeight: roleMetrics.height
                            FontMetrics { id: roleMetrics; font.family: Style.fontFamily; font.pixelSize: Style.fontSizeSmall }
                        }
                        LineText {
                            id: countLink
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: person.modelData.trackCount === 1 ? "1 track" : person.modelData.trackCount + " tracks"
                            color: Style.primary
                            font.pixelSize: Style.fontSizeSmall
                            font.underline: countArea.containsMouse
                            // Roon: the "N tracks" link filters the track list to that person.
                            MouseArea {
                                id: countArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: creditedOn.get().openFor(person.modelData)
                            }
                        }
                    }
                    StateLayer {
                        id: personArea
                        anchors.fill: parent
                        onClicked: { if (personCtx.consumeClick()) return; if (person.modelData.role === "Label" && !person.modelData.key) Window.window.openLabel(person.modelData.name); else root.openArtist(person.modelData.key); }
                    }
                    // Right-click / long-press: the artist menu (the tile's oid is the PerformerLite object).
                    ContextTap {
                        id: personCtx
                        onRequested: (x, y) => { if (person.modelData.oid) Ui.contextMenu("artist", String(person.modelData.oid), person, x, y, { title: person.modelData.name || "", image: person.modelData.image || "", round: true }); }
                    }
                }
            }
        }
        // Nobody credited (Roon has no credits for this album), or still loading them.
        Rectangle {
            visible: root.tab === "credits" && (root.album.credited || []).length === 0
            width: parent.width
            height: 120
            radius: Style.cornerRadiusXL
            color: Style.hostChipSurface
            Column {
                anchors.centerIn: parent
                spacing: Style.spacingS
                DIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "group"; size: Style.iconSizeLarge; color: Style.onSurfaceVariant }
                LineText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: root.album.credited === undefined ? "Loading the credits…" : "Loom has no credits for this album."
                    color: Style.onSurfaceVariant
                }
            }
        }

        Column {
            visible: root.tab === "tracks"
            width: parent.width
            spacing: 2
            // Roon's track toolbar: heart filter, All discs, Filter (and the person picked on the Credits tab).
            Flow {
                width: parent.width
                spacing: Style.spacingS
                bottomPadding: Style.spacingS
                LoomChip {
                    iconName: "favorite"
                    selected: root.onlyFavorites
                    onClicked: root.onlyFavorites = !root.onlyFavorites
                    Accessible.name: "Only favourites"
                }
                // A dropdown chip like the toolbar's other chips (Focus opens its menu the same way).
                LoomChip {
                    id: discChip
                    visible: !!root.album.multiDisc
                    iconName: "album"
                    text: root.discFilter ? "Disc " + root.discFilter : "All discs"
                    trailingIconName: "arrow_drop_down"
                    selected: root.discFilter > 0
                    onClicked: discMenu.open()
                    Accessible.role: Accessible.ComboBox
                    ActionMenu {
                        id: discMenu
                        y: discChip.height + Style.spacingXS
                        items: [{ text: "All discs", action: "0", checked: root.discFilter === 0 }]
                            .concat(Array.from({ length: root.album.discs || 0 }, (_, i) => ({ text: "Disc " + (i + 1), action: String(i + 1), checked: root.discFilter === i + 1 })))
                        onTriggered: a => root.discFilter = Number(a)
                    }
                }
                FilterField { onChanged: t => root.trackFilter = t }
                LoomChip {
                    iconName: "checklist"
                    text: "Select"
                    selected: root.selecting
                    onClicked: trackSel.toggleMode()
                }
                LoomChip {
                    id: focusChip
                    iconName: "filter_alt"
                    text: "Focus"
                    onClicked: focusMenu.open()
                    ActionMenu {
                        id: focusMenu
                        y: focusChip.height
                        items: {
                            const seen = {}, out = [];
                            const groups = [["Composers", "composedBy"], ["Performers", "performedBy"], ["Conductors", "conductedBy"], ["Ensembles", "ensembles"]];
                            for (const g of groups) {
                                const ppl = [];
                                for (const t of (root.album.tracks || []))
                                    for (const p of (t[g[1]] || []))
                                        if (p && p.key && !seen[g[1] + p.key]) { seen[g[1] + p.key] = true; ppl.push(p); }
                                if (ppl.length) { out.push({ header: true, text: g[0] }); for (const p of ppl) out.push({ text: p.name, action: String(p.key) + "\u0001" + p.name, checked: !!root.creditFilter && root.creditFilter.key === p.key }); }
                            }
                            return out;
                        }
                        onTriggered: a => { const i = a.indexOf("\u0001"); root.creditFilter = { key: a.slice(0, i), name: a.slice(i + 1) }; }
                    }
                }
                LoomChip {
                    visible: !!root.creditFilter
                    text: root.creditFilter ? root.creditFilter.name : ""
                    iconName: "badge"
                    selected: true
                    removable: true
                    onClicked: root.creditFilter = null
                    onRemoved: root.creditFilter = null
                }
            }
            // A focus that hides tracks: "N tracks with <name>" and "View complete album".
            Row {
                visible: !!root.creditFilter
                spacing: Style.spacingL
                LineText { text: root.creditFilter ? (root.shownTracks.length === 1 ? "1 track with " : root.shownTracks.length + " tracks with ") + root.creditFilter.name : ""; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                LinkText { text: "View complete album"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter; onActivated: root.creditFilter = null }
            }
            LineText {
                visible: root.shownTracks.length === 0 && (root.album.tracks || []).length > 0
                text: "No tracks match."
                color: Style.onSurfaceVariant
                topPadding: Style.spacingM
            }
            Repeater {
                id: tracks
                model: root.shownTracks
                delegate: Column {
                    id: trackWrap
                    required property var modelData
                    required property int index
                    readonly property var allTracks: root.shownTracks
                    readonly property int discNum: modelData.disc || 1
                    readonly property bool startsDisc: !!root.album.multiDisc && (index === 0 || (allTracks[index - 1].disc || 1) !== discNum)
                    readonly property bool endsDisc: !root.album.multiDisc ? (index === tracks.count - 1) : (index === tracks.count - 1 || (allTracks[index + 1].disc || 1) !== discNum)
                    readonly property var discMeta: (root.album.discHeaders || {})[String(discNum)] || ({})
                    width: col.width
                    spacing: 2

                    // Multi-disc section header (Roon's Disc N header + Play disc).
                    Item {
                        id: discHead
                        // The ruler jumps here.
                        Component.onCompleted: if (trackWrap.startsDisc) { const m = Object.assign({}, root.discHeads); m[trackWrap.discNum] = discHead; root.discHeads = m; }
                        // A header that goes (another album, a filter) leaves the ruler with it.
                        Component.onDestruction: if (root.discHeads[trackWrap.discNum] === discHead) { const m = Object.assign({}, root.discHeads); delete m[trackWrap.discNum]; root.discHeads = m; }
                        visible: trackWrap.startsDisc
                        width: parent.width
                        height: visible ? 64 : 0
                        Row {
                            anchors.left: parent.left
                            anchors.right: playDiscBtn.left
                            anchors.rightMargin: Style.spacingM
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: Style.spacingS
                            spacing: Style.spacingM
                            // The disc's own cover opens dialog_disc_cover.
                            CoverArt {
                                visible: !!trackWrap.discMeta.image
                                width: 48; height: 48
                                imageKey: trackWrap.discMeta.image || ""
                                radius: Style.cornerRadiusS
                                anchors.verticalCenter: parent.verticalCenter
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: discCover.get().openWith(trackWrap.discMeta.image) }
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                LineText {
                                    text: trackWrap.discMeta.title || ("Disc " + trackWrap.discNum)
                                    font.pixelSize: Style.fontSizeLarge
                                    font.weight: Style.fontWeightMedium
                                }
                                LineText {
                                    readonly property int tc: trackWrap.discMeta.tracks || 0
                                    readonly property int sec: trackWrap.discMeta.lengthSeconds || 0
                                    text: [trackWrap.discMeta.date || "", tc ? (tc === 1 ? "1 song" : tc + " songs") + (sec > 0 ? " " + Ui.formatTime(sec) : "") : ""].filter(x => !!x).join(" · ")
                                    font.pixelSize: Style.fontSizeSmall
                                    color: Style.onSurfaceVariant
                                }
                            }
                            // A disc that is an album of its own: its other versions (dialog_disc_versions).
                            LinkText {
                                visible: !!trackWrap.discMeta.memberAlbumKey
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Other versions"
                                color: Style.primary
                                onActivated: { Roon.muse("discVersions", { disc: trackWrap.discNum, key: trackWrap.discMeta.memberAlbumKey }); discVersions.get().open(); }
                            }
                        }
                        LoomButton {
                            id: playDiscBtn
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: Style.spacingXS
                            variant: "tonal"
                            buttonHeight: Style.buttonHeightXS
                            iconName: "play_arrow"
                            text: "Play disc"
                            onClicked: Roon.playAlbumDisc(trackWrap.discNum, "now")
                        }
                    }

                    ListRow {
                        id: tr
                        readonly property var modelData: trackWrap.modelData
                        readonly property int index: trackWrap.index
                        width: col.width
                        height: Math.max(64, trackText.implicitHeight + Style.spacingM * 2)
                        first: root.album.multiDisc ? trackWrap.startsDisc : (index === 0)
                        last: trackWrap.endsDisc
                        // Roon: a track's play button plays it and the rest of the album after it. While selecting, a click picks.
                        readonly property bool ticked: root.selecting && trackSel.ticked(String(modelData.oid || ""))
                        Component.onCompleted: if (root.isHighlighted(modelData) && !root.highlightScrolled) { root.highlightScrolled = true; Qt.callLater(() => root.contentY = Math.max(0, Math.min(root.contentHeight - root.height, tr.mapToItem(root.contentItem, 0, 0).y - root.height / 3))); }
                        selectable: true
                        onSelectRequested: { if (!trackSel.active) trackSel.begin(); root.pickTrack(modelData); }
                        onClicked: root.selecting ? root.pickTrack(modelData) : Roon.playAlbumTrack(modelData._i, "from")
                        onContextRequested: (x, y) => root.trackMenu(tr.modelData.oid, tr.pointerAt(x, y), root.trackHint(tr.modelData))
                        readonly property bool nowPlaying: !!tr.modelData.key && tr.modelData.key === Roon.nowPlayingInfo.trackKey
                        selected: nowPlaying || ticked || root.isHighlighted(modelData)
                        opacity: tr.modelData.hidden ? 0.55 : 1
                        // Fixed leading column like Roon: ▶ always (the bars while it plays), then the
                        // "disc - track" number when that setting is on. Nothing appears or moves on hover.
                        Item {
                            id: lead
                            width: 32; height: 32
                            anchors.verticalCenter: parent.verticalCenter
                            NowPlayingBars { anchors.centerIn: parent; visible: tr.nowPlaying && !root.selecting; color: Style.onSecondaryContainer }
                            DIcon {
                                anchors.centerIn: parent
                                visible: !tr.nowPlaying && !root.selecting
                                name: "play_circle"
                                filled: true
                                size: Style.iconSize
                                color: Style.primary
                            }
                            DIcon {
                                anchors.centerIn: parent
                                visible: root.selecting
                                name: tr.ticked ? "check_circle" : "radio_button_unchecked"
                                filled: tr.ticked
                                size: Style.iconSize
                                color: tr.ticked ? Style.primary : Style.onSurfaceVariant
                            }
                        }
                        LineText {
                            id: num
                            anchors.left: lead.right
                            anchors.leftMargin: Roon.showTrackNumbers ? Style.spacingS : 0
                            width: Roon.showTrackNumbers ? 44 : 0
                            anchors.verticalCenter: parent.verticalCenter
                            // Roon writes "disc - track" (1 - 1) when track numbers are on.
                            text: !Roon.showTrackNumbers || !tr.modelData.number ? "" : (tr.modelData.disc ? tr.modelData.disc + " - " : (root.album.discs > 1 ? "" : "1 - ")) + tr.modelData.number
                            color: Style.onSurfaceVariant
                            font.features: { "tnum": 1 }
                        }
                        Column {
                            id: trackText
                            anchors.left: num.right
                            anchors.leftMargin: Style.spacingM
                            anchors.right: dur.left
                            anchors.rightMargin: Style.spacingL
                            anchors.verticalCenter: parent.verticalCenter
                            LineText { width: parent.width; text: tr.modelData.title || ""; font.pixelSize: Style.fontSizeLarge }
                            LineText {
                                visible: !!root.album.mixedFormats && !!tr.modelData.format
                                width: parent.width
                                text: tr.modelData.format || ""
                                font.pixelSize: Style.fontSizeSmall
                                font.weight: Style.fontWeightMedium
                                color: Style.onSurfaceVariant
                            }
                            // Roon's credit lines (survey: docs/roon-ui-survey.md "Track credit lines").
                            CreditLine { width: parent.width; label: "Performed by"; people: root.credits(tr.modelData).performed; onOpenArtist: key => root.openArtist(key) }
                            CreditLine { width: parent.width; label: "Composed by"; people: root.credits(tr.modelData).composed; onOpenArtist: key => root.openArtist(key) }
                            CreditLine { width: parent.width; label: "Arranged by"; people: root.credits(tr.modelData).arranged; onOpenArtist: key => root.openArtist(key) }
                            CreditLine { width: parent.width; label: "Lyrics by"; people: root.credits(tr.modelData).lyrics; onOpenArtist: key => root.openArtist(key) }
                            // Roon's other track info lines: librettists, conductors, ensembles, where and when.
                            CreditLine { width: parent.width; visible: people.length > 0; label: "Libretto by"; people: tr.modelData.librettistsBy || []; onOpenArtist: key => root.openArtist(key) }
                            CreditLine { width: parent.width; visible: people.length > 0; label: "Conducted by"; people: tr.modelData.conductedBy || []; onOpenArtist: key => root.openArtist(key) }
                            CreditLine { width: parent.width; visible: people.length > 0; label: "Ensemble"; people: tr.modelData.ensembles || []; onOpenArtist: key => root.openArtist(key) }
                            LineText {
                                width: parent.width
                                visible: text !== ""
                                text: [tr.modelData.location || "", tr.modelData.performanceDate || "", root.album.mixedFormats && tr.modelData.format ? tr.modelData.format : "", tr.modelData.kbps ? tr.modelData.kbps + " kbps" : ""].filter(x => !!x).join(" · ")
                                font.pixelSize: Style.fontSizeSmall
                                color: Style.onSurfaceVariant
                            }
                            CreditLine { width: parent.width; label: "Playlists:"; people: Roon.showPlaylistLinks ? (tr.modelData.playlists || []) : []; onOpenArtist: key => root.openPlaylist(key) }
                            TagChipLine { width: parent.width; tags: Roon.showTagLinks ? (tr.modelData.tags || []) : []; itemKind: "track"; itemOid: String(tr.modelData.oid || ""); onOpenTag: key => root.openTag(key) }
                        }
                        // Right side, Roon's order: versions, heart, length, plays, ⋯.
                        Row {
                            id: dur
                            anchors.right: more.left
                            anchors.rightMargin: Style.spacingS
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Style.spacingM
                            // Roon's ◉N (Album::GetWorkCounts): recordings of this composition, library + streaming,
                            // or library only with "Show library counts for recordings" (Roon's two icons).
                            Item {
                                readonly property bool libraryOnly: !!Roon.prefs.libraryCounts
                                readonly property int count: (libraryOnly ? tr.modelData.libraryRecordings : tr.modelData.recordings) || 0
                                visible: count > 1
                                width: recRow.implicitWidth + Style.spacingS
                                height: 28
                                anchors.verticalCenter: parent.verticalCenter
                                Row {
                                    id: recRow
                                    anchors.centerIn: parent
                                    spacing: 2
                                    DIcon { name: parent.parent.libraryOnly ? "library_music" : "album"; size: Style.iconSizeSmall; color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
                                    LineText { text: parent.parent.count; color: Style.primary; font.pixelSize: Style.fontSizeSmall; anchors.verticalCenter: parent.verticalCenter }
                                }
                                StateLayer {
                                    id: recMouse
                                    cornerRadius: height / 2
                                    anchors.fill: parent
                                    onClicked: if (tr.modelData.workId) root.openWork(tr.modelData.workId)
                                }
                                ToolTip.visible: recMouse.containsMouse
                                ToolTip.text: count + (libraryOnly ? " recordings in your library" : " recordings")
                            }
                            DIcon {
                                visible: !!tr.modelData.isPick
                                name: "workspace_premium"; filled: true; size: Style.iconSizeSmall; color: Style.tertiary
                                anchors.verticalCenter: parent.verticalCenter
                                ToolTip.visible: pickTip.containsMouse; ToolTip.text: "Pick"
                                MouseArea { id: pickTip; anchors.fill: parent; hoverEnabled: true }
                            }
                            DIcon {
                                visible: !!tr.modelData.hidden
                                name: "visibility_off"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant
                                anchors.verticalCenter: parent.verticalCenter
                                ToolTip.visible: hidTip.containsMouse; ToolTip.text: "Hidden"
                                MouseArea { id: hidTip; anchors.fill: parent; hoverEnabled: true }
                            }
                            // M3 toggle icon button: outlined heart at rest, filled in primary when on.
                            LoomIconButton {
                                iconColor: iconFilled ? Style.primary : Style.onSurfaceVariant
                                iconName: "favorite"
                                variant: "standard"
                                iconFilled: !!tr.modelData.favorite
                                iconSize: Style.iconSizeSmall
                                buttonSize: 32
                                tooltipText: tr.modelData.favorite ? "Remove from favourites" : "Add to favourites"
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: Roon.trackAction(tr.modelData.oid, tr.modelData.favorite ? "unfavorite" : "favorite")
                            }
                            LineText {
                                width: 44
                                horizontalAlignment: Text.AlignRight
                                anchors.verticalCenter: parent.verticalCenter
                                text: Ui.formatTime(tr.modelData.length)
                                color: Style.onSurfaceVariant
                                font.features: { "tnum": 1 }
                            }
                            Row {
                                width: 44   // Roon shows ▶0 too, so the column never collapses
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                DIcon { name: "play_arrow"; filled: true; size: Style.iconSizeSmall; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                                LineText { text: tr.modelData.plays || 0; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; anchors.verticalCenter: parent.verticalCenter; font.features: { "tnum": 1 } }
                                MouseArea { id: playsHover; width: 44; height: parent.height; hoverEnabled: true; acceptedButtons: Qt.NoButton }
                                Loader { active: playsHover.containsMouse && !!tr.modelData.lastPlayed; sourceComponent: Item { LoomTooltip { target: playsHover; text: "Last played " + tr.modelData.lastPlayed } } }
                            }
                        }
                        // Narrow rows: the credits button (Roon's menu_track_credits).
                        LoomIconButton {
                            id: creditsBtn
                            visible: Ui.compact && root.creditItems(tr.modelData).length > 0
                            anchors.right: more.left; anchors.verticalCenter: parent.verticalCenter
                            iconName: "badge"; tooltipText: "Credits"
                            onClicked: { creditsMenu.track = tr.modelData; creditsMenu.parent = creditsBtn; creditsMenu.x = creditsBtn.width - creditsMenu.width; creditsMenu.y = creditsBtn.height; creditsMenu.open(); }
                        }
                        LoomIconButton { id: more; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "more_horiz"; tooltipText: "More"; onClicked: root.trackMenu(tr.modelData.oid, more, root.trackHint(tr.modelData)) }
                    }
                }
            }
        }

        // Roon's sections under the track list: more by the artist in the library, recommendations, similar albums.
        component AlbumShelf: Carousel {
            property var rows: []
            width: parent ? parent.width : 0
            visible: rows.length > 0
            itemWidth: Ui.coverCell
            itemHeight: Ui.coverCell + 72
            model: rows
            delegate: Item {
                required property var modelData
                width: Ui.coverCell; height: Ui.coverCell + 72
                AlbumCell { width: parent.width; imageKey: modelData.image || ""; title: modelData.title || ""; subtitle: modelData.artist || ""; detail: modelData.format || ""; onClicked: root.openAlbum(modelData.key); menuKind: "album"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key }); playable: true; onPlayClicked: Roon.playAlbum(modelData.key, "now") }
            }
        }
        // A shelf with tabs in its header, [{value, text, rows}]; one that has nothing isn't there.
        component TabShelf: AlbumShelf {
            id: ts
            property var tabs: []
            property string which: ""
            readonly property var filled: tabs.filter(t => (t.rows || []).length > 0)
            readonly property var current: filled.find(t => t.value === which) || filled[0] || ({ value: "", rows: [] })
            rows: current.rows
            headerExtra: filled.length > 1 ? group : null
            Component {
                id: group
                ConnectedButtonGroup { buttonHeight: Style.buttonHeightXS; options: ts.filled; value: ts.current.value; onSelected: v => ts.which = v }
            }
        }
        TabShelf {
            title: "More from " + (root.album.artist || "this artist") + (filled.length === 1 && current.value === "library" ? " in your library" : "")
            tabs: [{ value: "library", text: "My library", rows: (root.album.moreFromArtist || []).filter(a => a.key !== root.album.key) },
                   { value: "timeline", text: root.album.moreFromArtistTimelineTitle || "Popular releases", rows: root.album.moreFromArtistTimeline || [] }]
        }
        AlbumShelf { title: "Recommended for you"; rows: root.album.recommended || [] }
        AlbumShelf { title: "Similar albums"; rows: root.album.similar || [] }
        // Roon's other one-boxes under the tracks: collaborators, similar performers, the genre, nugs shows.
        AlbumShelf { title: "More from collaborators"; rows: (root.album.moreFromCollaborators || {}).albums || [] }
        Carousel {
            width: col.width
            visible: (root.album.similarPerformers || []).length > 0
            title: "Similar performers"
            itemWidth: 160
            itemHeight: 200
            model: root.album.similarPerformers || []
            delegate: Item {
                required property var modelData
                width: 160; height: 200
                AlbumCell { width: parent.width; circle: true; imageKey: modelData.image || ""; title: modelData.title || modelData.name || ""; onClicked: root.openArtist(modelData.key); menuKind: "artist"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.name || "", image: modelData.image || "", round: true }) }
            }
        }
        Repeater {
            model: root.album.moreFromGenre || []
            delegate: AlbumShelf {
                id: genreShelf
                required property var modelData
                title: [modelData.header, modelData.title, modelData.subheader].filter(x => !!x).join(" ")
                rows: modelData.albums || []
                headerExtra: Component { LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: genreShelf.modelData.title; onClicked: root.openGenre(genreShelf.modelData.genre || genreShelf.modelData.title) } }
            }
        }
        TabShelf {
            readonly property var shows: root.album.nugsLiveShows || ({})
            title: shows.title || ""
            tabs: [{ value: "latest", text: "Latest", rows: shows.latest || [] }, { value: "popular", text: "Popular", rows: shows.popular || [] }]
        }
        AlbumShelf { title: "Fans also listened to"; rows: (root.album.nugsFansAlsoListenedTo || {}).albums || [] }
    }

    Lazy { id: tagPicker; TagPicker {} }
    // album_performers_menu: every album artist, each a link (a name without an id is plain).
    Lazy {
        id: performersMenu
        LoomDialog {
            id: performersMenu
            dialogWidth: 360
            Repeater {
                model: root.album.artists || []
                delegate: LinkText {
                    required property var modelData
                    text: modelData.name || ""
                    linkEnabled: !!modelData.key
                    color: linkEnabled ? Style.primary : Style.onSurface
                    onActivated: { performersMenu.close(); root.openArtist(modelData.key); }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: performersMenu.close() } ]
        }
    }
    // Roon's box-set ruler: a rail of "Disc N" labels on the right; a tap jumps to that disc, the current one is bold.
    property var discHeads: ({})
    Column {
        parent: root
        visible: !!root.album.multiDisc && Object.keys(root.discHeads).length > 2 && root.tab === "tracks"
        z: 40
        anchors.right: parent.right
        anchors.rightMargin: Style.spacingXS
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Repeater {
            model: Object.keys(root.discHeads).map(Number).sort((a, b) => a - b)
            delegate: Rectangle {
                required property var modelData
                readonly property Item head: root.discHeads[modelData] || null
                readonly property real headY: head ? head.mapToItem(root.contentItem, 0, 0).y : 0
                readonly property bool current: !!head && root.contentY + 80 >= headY
                                                && !(root.discHeads[modelData + 1] && root.contentY + 80 >= root.discHeads[modelData + 1].mapToItem(root.contentItem, 0, 0).y)
                width: lbl.implicitWidth + Style.spacingS * 2
                height: 22
                radius: 11
                color: current ? Style.secondaryContainer : Style.withAlpha(Style.chipSurfaceNested, 0.9)
                LineText { id: lbl; anchors.centerIn: parent; text: "Disc " + modelData; font.pixelSize: Style.fontSizeSmall; font.weight: parent.current ? Style.fontWeightBold : Style.fontWeight }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: if (parent.head) root.contentY = Math.max(0, Math.min(root.contentHeight - root.height, parent.headY - Style.spacingS)) }
            }
        }
    }
    // dialog_credits_track_listing: the person, "Credited on <album>", their tracks (a tap plays from there).
    Lazy {
        id: creditedOn
        LoomDialog {
            id: creditedOn
            property var person: ({})
            function openFor(p) { person = p || ({}); open(); }
            heading: person.name || ""
            dialogWidth: 520
            LineText { text: "Credited on " + (root.album.title || ""); color: Style.onSurfaceVariant }
            Repeater {
                model: (root.album.tracks || []).map((t, i) => Object.assign({ _i: i }, t)).filter(t => creditedOn.person.key && root.personIn(t, creditedOn.person.key))
                delegate: ListRow {
                    required property var modelData
                    width: parent.width
                    height: 56
                    onClicked: { Roon.playAlbumTrack(modelData._i, "now"); creditedOn.close(); }
                    Row {
                        anchors.fill: parent
                        spacing: Style.spacingM
                        LineText { width: 28; text: String(modelData.number || modelData._i + 1); color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                        Column {
                            width: parent.width - 28 - 60 - Style.spacingM * 2
                            anchors.verticalCenter: parent.verticalCenter
                            LineText { width: parent.width; text: modelData.title || ""; font.weight: Style.fontWeightMedium }
                        }
                        LineText { width: 60; horizontalAlignment: Text.AlignRight; text: Ui.formatTime(modelData.length || 0); color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: creditedOn.close() } ]
        }
    }
    // menu_albumdetails_rating: "Editorial rating" and "Your rating" (a second tap on the same value clears it).
    Lazy {
        id: ratingMenu
        LoomDialog {
            id: ratingMenu
            heading: "Rating"
            dialogWidth: 340
            LineText { text: "Editorial rating"; color: Style.onSurfaceVariant }
            StarRating { editable: false; value: root.album.rating !== undefined ? root.album.rating : -1 }
            LineText { text: "Your rating"; color: Style.onSurfaceVariant }
            StarRating {
                value: root.album.profileRating !== undefined ? root.album.profileRating : -1
                onRated: n => Roon.muse("albumRating", n > 0 && n !== root.album.profileRating ? { oid: root.album.oid, stars: n } : { oid: root.album.oid, clear: true })
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: ratingMenu.close() } ]
        }
    }
    // Fixed over the page (a Flickable's children scroll): the selection bar sits in the page's own parent.
    SelectionBar { parent: root.parent; sel: trackSel; visible: trackSel.active }
    // Roon's pinned title bar (scrolls back to the top).
    PinnedTitle { flick: root; title: root.album.title || "" }
}
