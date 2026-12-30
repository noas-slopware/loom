import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Album page, Roon's: cover (opens the image gallery) + date, title (double click copies it), album artists (each a link),
// type and genre chips, Add to Library, Play now split, heart (favorite, ban, none), Listen Later, tags, ⋯; the review beside
// the metadata block; tabs Tracks / Info (phones) / Credits / Versions; the track list with the Focus panel (Ctrl+G), disc
// headers with cover, play and "Other versions", the scroll ruler on box sets; under the list the one-box sections.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string tab: "tracks"
    property var versionSel: []                // library versions ticked for "Group selected versions" (oids)
    property bool focusOpen: false             // the Focus panel (Ctrl+G)
    property var creditedPerson: ({})          // the credits tile that opened the credited-on listing

    // Roon.album is one global: it is this page's only once it carries this page's key.
    readonly property bool current: !navArgs || !navArgs.key || String(Roon.album.key || "") === String(navArgs.key)
    // While the global holds another album (Back to this page from another one), the page keeps what it showed: emptied,
    // it was built again from nothing when its own album came back, a full refresh of the page on every Back.
    property var kept: ({})
    readonly property var a: current ? (Roon.album || ({})) : kept
    // Only this page's own item: a page just made is `current` for a moment (before its navArgs arrive) while the
    // global still holds the previous item.
    onAChanged: {
        if (!current || !navArgs || !navArgs.key || String(a.key || "") !== String(navArgs.key))
            return;
        kept = a;
        // Opened from a guest's artist page: it starts with a Focus on them, once ("View complete album" and other choices stay).
        const guest = a.openFocus || ({});
        if (!guestFocused && navArgs.performer && String(guest.key || "") === String(navArgs.performer)) {
            guestFocused = true;
            albumFocus.setPerson(guest.key);
        }
    }
    property bool guestFocused: false
    readonly property bool loaded: !!a.title
    readonly property string status: a.status || "InProgress"
    readonly property bool failed: !loaded && ["NotFound", "NetworkError", "NotLoggedIn", "Error", "Deleted"].indexOf(status) >= 0
    readonly property var tracks: a.tracks || []
    readonly property var credits: a.credited || []
    readonly property var versions: a.versions || []
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 34
    readonly property real coverSize: narrow ? Math.min(width - Kirigami.Units.gridUnit * 3, Kirigami.Units.gridUnit * 16) : Kirigami.Units.gridUnit * 15
    readonly property bool local: String(a.source || "local") === "local"
    readonly property bool hasVersions: versions.length > 1 && a.available !== false
    // The track toolbar: Focus, a disc, the heart, and a text Filter.
    property int discFilter: 0                 // 0 = all discs
    property bool heartOnly: false
    property string trackFilter: ""
    readonly property int discsShown: Math.max(discCount, a.multiDisc ? 2 : 1)
    AlbumFmt { id: fmt }

    // Roon's selection bar for the track list: tracks keyed by oid, in the order the list shows them.
    SelectionState {
        id: selState
        provider: function () { return page.shownTracks.filter(x => x.t.oid).map(x => ({ oid: String(x.t.oid), i: x.i })); }
    }
    // Screenshot hook: the selection bar with n tracks ticked.
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) selState.toggle(tracks[i + 1] ? tracks[i + 1].oid : "", i + 1); }
    function shotSelMenu() { shotBar(2); Qt.callLater(() => trackBar.openMenu(null)); }
    readonly property var shownTracks: tracks.map((t, i) => ({ t: t, i: i }))
        .filter(x => albumFocus.revision >= 0 && albumFocus.accepts(x.t))
        .filter(x => discFilter === 0 || (Number(x.t.disc) || 1) === discFilter)
        .filter(x => !heartOnly || !!x.t.favorite)
        .filter(x => trackFilter.trim() === "" || [x.t.title, (x.t.performedBy || []).map(p => p.name).join(" ")].join(" ").toLowerCase().indexOf(trackFilter.trim().toLowerCase()) >= 0)
    readonly property int discCount: {
        let m = 1;
        for (const t of tracks)
            m = Math.max(m, Number(t.disc) || 1);
        return m;
    }

    title: a.title || "Album"

    // Screenshot hooks ("album@shotMenu", ...): menus and dialogs of this page.
    function shotMenu() { Router.window.openContextMenu("album", "", { context: "albumPage", header: true, local: true, inLibrary: true, title: a.title || "", subtitle: a.artist || "", image: a.image || "", artists: a.artists || [] }); }
    function shotGallery() { gallery.open(); }
    function shotGalleryInfo() { gallery.open(); Qt.callLater(() => gallery.shotInfo()); }
    function shotGalleryConfirm() { gallery.open(); Qt.callLater(() => gallery.shotConfirm()); }
    function shotFullscreen() { fullscreen.url = "file://" + String(Roon.albumImages && Roon.albumImages.images && Roon.albumImages.images[0] ? Roon.albumImages.images[0].url : "").replace(/^file:\/\//, ""); fullscreen.open(); }
    function shotDocs() { docPicker.open(); }
    function shotDiscCover() { discCover.imageKey = a.image || ""; discCover.open(); }
    function shotDiscVersions() { discVersions.openFor(2, "243503"); }
    function shotRating() { ratingPopup.open(); }
    function shotCredited() { creditedPerson = credits[0] || ({}); credited.open(); }
    function shotChooser() { chooser.open(); }
    function shotBigImage() { bigImage.show(a.image || ""); }
    function shotFocus() { focusOpen = true; albumFocus.cycle("composers", (tracks[0].composedBy || [])[0] ? String(tracks[0].composedBy[0].key) : ""); Qt.callLater(() => shotScrolled(560)); }
    function shotFocusOpen() { focusOpen = true; }
    function shotCredits() { selectTab("credits"); }
    function shotVersions() { selectTab("versions"); }
    function shotInfoTab() { selectTab("info"); }
    function shotScrolled(px) { if (page.flickable) page.flickable.contentY = Number(px) || 600; }
    // Share links with a track (Main.openDeepLink): the Tracks tab with that track marked and scrolled to.
    property string highlightKey: ""
    function highlightTrack(key) {
        highlightKey = String(key || "");
        if (highlightKey === "")
            return;
        selectTab("tracks");
        highlightTimer.restart();
        Qt.callLater(scrollToHighlight);
    }
    function scrollToHighlight() {
        if (highlightKey === "" || !page.flickable)
            return;
        for (let i = 0; i < trackRepeater.count; i++) {
            const it = trackRepeater.itemAt(i);
            if (it && String(it.track.key || "") === highlightKey) {
                const y = it.mapToItem(page.flickable.contentItem, 0, 0).y;
                page.flickable.contentY = Math.max(0, Math.min(Math.max(0, page.flickable.contentHeight - page.flickable.height), y - Kirigami.Units.gridUnit * 6));
                return;
            }
        }
    }
    onTracksChanged: if (highlightKey !== "") Qt.callLater(scrollToHighlight)
    Timer { id: highlightTimer; interval: 6000; onTriggered: page.highlightKey = "" }
    function reload() {
        if (navArgs && navArgs.key)
            Roon.openAlbum(String(navArgs.key), String(navArgs.performer || ""));
    }
    // Screenshots: key "<key>@shotXxx" calls that hook once the page has its data.
    Timer {
        id: shotTimer
        property string fn: ""
        interval: 1500
        onTriggered: { if (typeof page[fn] === "function") page[fn](shotArg); }
    }
    property string shotArg: ""
    function selectTab(id) {
        if (id.indexOf("shot") === 0) {
            shotTimer.fn = id;
            shotTimer.restart();
            return;
        }
        if (id === tab)
            return;
        tab = id;
        Router.window.setArgs(Object.assign({}, navArgs || ({}), { tab: id }));
    }
    onNavArgsChanged: {
        const t = navArgs && navArgs.tab ? String(navArgs.tab) : "";
        if (t !== "")
            tab = t;
    }
    // Roon's "N tracks" under a person on the Credits tab: the Tracks tab, narrowed to them (the Focus panel's People column).
    function showCreditedTracks(person) {
        albumFocus.setPerson(person.key);
        focusOpen = true;
        selectTab("tracks");
    }
    // Roon: a "Label" role builds the default album focus with the label and opens the album browser.
    function openLabel(name) {
        Roon.setAlbumsView({ focus: [{ column: "labels", id: name, text: name, exclude: false }], favorites: false, filter: "" });
        Router.window.showPage("albums", "");
    }
    function copyTitle() {
        if (!a.title) {
            Router.window.showPassiveNotification("Failed to copy to clipboard");
            return;
        }
        clip.text = a.title;
        clip.selectAll();
        clip.copy();
        Router.window.showPassiveNotification("Copied to clipboard");
    }
    TextEdit { id: clip; visible: false }
    Shortcut { sequence: "Ctrl+G"; enabled: page.isCurrentPage && page.tab === "tracks" && page.tracks.length > 1; onActivated: page.focusOpen = !page.focusOpen }

    // Roon's pinned title bar line (album_detail.scroll_to_top): the name slides in once the header has scrolled away; a click glides to the top.
    titleDelegate: Component { PinnedTitle { flickable: page.flickable; title: page.a.title || "" } }

    // ---------------------------------------------------------------- dialogs
    AlbumGalleryDialog {
        id: gallery
        oid: page.a.oid || ""
        documents: page.a.documents || []
        onOpenDocuments: docPicker.open()
        onOpenFullscreen: url => { fullscreen.imageKey = ""; fullscreen.url = url; fullscreen.open(); }
    }
    ImageViewer { id: fullscreen; closeLabel: "Close" }
    ImageViewer {
        id: discCover
        opensFullscreen: true
        onFullscreenRequested: { fullscreen.url = ""; fullscreen.imageKey = discCover.imageKey; fullscreen.open(); }
    }
    BigImageDialog { id: bigImage }
    DocumentPickerDialog { id: docPicker; documents: page.a.documents || [] }
    DiscVersionsDialog { id: discVersions }
    RatingPopup { id: ratingPopup; album: page.a }
    CreditedListingDialog {
        id: credited
        person: page.creditedPerson
        album: page.a
        onShowTracks: person => page.showCreditedTracks(person)
    }
    CreditsMenu { id: chooser; parent: Controls.Overlay.overlay; sections: [{ title: "", people: page.a.artists || [] }] }

    ColumnLayout {
        spacing: Ui.blockGap

        // ------------------------------------------------------------ load, error and deleted states
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 4
            visible: !page.loaded
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                visible: !page.failed
                running: visible
            }
            Kirigami.Icon {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                visible: page.failed
                source: page.status === "Deleted" ? "edit-delete" : "dialog-warning"
                opacity: 0.6
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 3
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: page.failed ? (page.a.statusText || "") : (page.a.statusText || "Loading album...")
                color: page.failed ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            }
        }

        GridLayout {
            Layout.fillWidth: true
            visible: page.loaded
            columns: page.narrow ? 1 : 2
            columnSpacing: Kirigami.Units.gridUnit * 1.5
            rowSpacing: Kirigami.Units.largeSpacing

            CoverImage {
                Layout.alignment: page.narrow ? Qt.AlignHCenter : Qt.AlignTop
                Layout.preferredWidth: page.coverSize
                Layout.preferredHeight: page.coverSize
                imageKey: page.a.image || ""
                requestSize: 600
                radius: Kirigami.Units.cornerRadius * 2
                shadow: true
                opacity: page.a.hidden ? 0.6 : 1
                // Roon: the cover opens the image gallery, only when the album has images.
                TapHandler { enabled: (Number(page.a.imageCount) || 0) > 0; onTapped: gallery.open() }
                HoverHandler { cursorShape: (Number(page.a.imageCount) || 0) > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: page.narrow ? Qt.AlignTop : Qt.AlignBottom
                spacing: Kirigami.Units.smallSpacing

                Controls.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: page.a.date || page.a.releaseDate || page.a.year || ""
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: page.a.title || ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    // Roon copies the title with a gesture and says "Copied to clipboard".
                    TapHandler { acceptedButtons: Qt.LeftButton; gesturePolicy: TapHandler.WithinBounds; onDoubleTapped: page.copyTitle() }
                    Controls.ToolTip.visible: ClientOptions.tooltips && titleHover.hovered
                    Controls.ToolTip.text: "Double click to copy"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay * 2
                    HoverHandler { id: titleHover }
                }
                LinkLine {
                    Layout.fillWidth: true
                    visible: !(page.narrow && (page.a.artists || []).length > 1)
                    links: page.a.artists || []
                    kind: "artist"
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                    color: Kirigami.Theme.textColor
                }
                // Roon's album_performers_menu: one button stands for several artists on a phone.
                Controls.Button {
                    visible: page.narrow && (page.a.artists || []).length > 1
                    flat: true
                    text: (page.a.artists || []).length + " artists"
                    icon.name: "user"
                    onClicked: chooser.open()
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: (page.a.artists || []).length === 0 && !!page.a.artist
                    text: page.a.artist || ""
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                    wrapMode: Text.Wrap
                }
                Flow {
                    Layout.fillWidth: true
                    visible: !!page.a.typeName || (page.a.genres || []).length > 0 || (page.a.tags || []).length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        visible: !!page.a.typeName
                        height: Kirigami.Units.gridUnit * 1.8
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: Kirigami.Units.smallSpacing
                        text: page.a.typeName || ""
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.disabledTextColor
                    }
                    // Roon: tags first (light blue), then genres; a tag opens the tag page, a genre the genre page.
                    Repeater {
                        model: page.a.tags || []
                        delegate: Kirigami.Chip {
                            required property var modelData
                            text: modelData.name || ""
                            closable: false
                            icon.name: "tag"
                            onClicked: Router.go("tag", modelData.key || modelData.oid)
                        }
                    }
                    Repeater {
                        model: page.a.genres || []
                        delegate: Kirigami.Chip {
                            required property string modelData
                            text: modelData
                            closable: false
                            onClicked: Router.go("genre", modelData)
                        }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    spacing: Kirigami.Units.smallSpacing
                    visible: page.loaded
                    // Roon: "Add to Library", hidden for a Local album, a banned one or a show.
                    Controls.Button {
                        visible: !page.local && !page.a.inLibrary && !page.a.banned && !page.a.isShow
                        icon.name: "list-add"
                        text: "Add to Library"
                        onClicked: Roon.albumAction("addLibrary")
                    }
                    PlaySplitButton {
                        kind: "album"
                        onPlay: how => Roon.playAlbum(page.a.key, how)
                    }
                    // The heart cycles favorite, banned, none (a double tap does the same).
                    Controls.ToolButton {
                        id: heart
                        readonly property bool banned: !!page.a.banned
                        readonly property bool fav: !!page.a.favorite
                        icon.name: banned ? "dialog-cancel" : fav ? "emblem-favorite" : "emblem-favorite-symbolic"
                        icon.color: banned || fav ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                        text: banned ? "Remove ban" : fav ? "Ban this album" : "Add to favorites"
                        display: Controls.AbstractButton.IconOnly
                        checked: banned || fav
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Roon.albumAction(banned ? "unban" : fav ? "ban" : "favorite")
                    }
                    Controls.ToolButton {
                        icon.name: "chronometer"
                        text: page.a.listenLater ? "Remove from listen later" : "Add to listen later"
                        display: Controls.AbstractButton.IconOnly
                        checkable: true
                        checked: !!page.a.listenLater
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Roon.albumAction(page.a.listenLater ? "removeListenLater" : "listenLater")
                    }
                    ArcDownloadButton { type: "album"; itemId: String(page.a.oid || page.a.key || ""); downloadable: !!page.a.downloadable }
                    Controls.ToolButton {
                        icon.name: "tag"
                        text: "Tags"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Router.window.openTagPicker("album")
                    }
                    Controls.ToolButton {
                        icon.name: "overflow-menu"
                        text: "More"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Router.window.openContextMenu("album", "", { context: "albumPage", header: true, title: page.a.title || "", subtitle: page.a.artist || "",
                                                                                 image: page.a.image || "", artists: page.a.artists || [] })
                    }
                }
                // A phone folds the facts into the header: one wrapped line, then Rating and the Images links.
                AlbumMeta {
                    Layout.fillWidth: true
                    visible: page.narrow
                    folded: true
                    album: page.a
                    onOpenGallery: gallery.open()
                    onOpenDocuments: docPicker.open()
                    onOpenRating: anchor => ratingPopup.open()
                    onOpenUnidentified: Router.window.openEditor("album", page.a.oid || "")
                }
            }
        }

        // ------------------------------------------------------------ the review beside its facts (desktop)
        Kirigami.AbstractCard {
            Layout.fillWidth: true
            visible: page.loaded && !page.narrow
            contentItem: RowLayout {
                spacing: Kirigami.Units.gridUnit
                AlbumReview {
                    id: reviewDesk
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    reviews: page.a.reviews || []
                    isShow: !!page.a.isShow
                }
                AlbumMeta {
                    id: metaDesk
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 18
                    Layout.alignment: Qt.AlignTop
                    album: page.a
                    onOpenGallery: gallery.open()
                    onOpenDocuments: docPicker.open()
                    onOpenRating: anchor => ratingPopup.open()
                    onOpenUnidentified: Router.window.openEditor("album", page.a.oid || "")
                }
            }
        }

        PageTabs {
            Layout.fillWidth: true
            visible: page.loaded
            currentId: page.tab
            tabs: [
                { id: "tracks", label: "Tracks" },
                { id: "info", label: "Info", visible: page.narrow },
                { id: "credits", label: "Credits", visible: page.credits.length > 0 },
                { id: "versions", label: "Versions", visible: page.hasVersions }
            ]
            onSelected: id => page.selectTab(id)
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: page.loaded && page.tab === "tracks" && page.tracks.length === 0
            running: visible
        }

        // ---------------------------------------------------------------- Info (phones): genres, review, facts
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.loaded && page.tab === "info"
            spacing: Kirigami.Units.largeSpacing
            AlbumReview {
                Layout.fillWidth: true
                reviews: page.a.reviews || []
                isShow: !!page.a.isShow
                narrow: true
            }
            AlbumMeta {
                Layout.fillWidth: true
                album: page.a
                onOpenGallery: gallery.open()
                onOpenDocuments: docPicker.open()
                onOpenRating: anchor => ratingPopup.open()
                onOpenUnidentified: Router.window.openEditor("album", page.a.oid || "")
            }
        }

        // ---------------------------------------------------------------- Tracks
        ColumnLayout {
            id: trackColumn
            Layout.fillWidth: true
            visible: page.loaded && page.tab === "tracks"
            spacing: 0

            // "View complete album on TIDAL / Qobuz / KKBOX": a library album that is only part of a streaming one.
            Repeater {
                model: page.a.completeAlbum || []
                delegate: Controls.ItemDelegate {
                    id: banner
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.bottomMargin: Kirigami.Units.smallSpacing
                    onClicked: Roon.muse("openStreamingAlbum", { service: modelData.service, id: modelData.id })
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        CoverImage {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                            imageKey: page.a.image || ""
                            requestSize: 120
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: page.a.title || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                            Controls.Label { Layout.fillWidth: true; text: banner.modelData.text || ""; elide: Text.ElideRight; color: Kirigami.Theme.linkColor }
                        }
                        Kirigami.Icon { source: "go-next"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Kirigami.Units.iconSizes.small }
                    }
                }
            }

            // Roon's selection bar once Select (or Ctrl+click) starts it: the count, Play, ⋯ and ✕, as loomd describes them.
            SelectionBar {
                id: trackBar
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                visible: selState.active
                sel: selState
                surface: "album"
                kind: "track"
                menuContext: "albumTrack"
                dropdown: false
            }
            // Roon's track toolbar: Select, Focus (Ctrl+G), All discs, the heart, Filter.
            Flow {
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                visible: page.tracks.length > 1 && !selState.active
                spacing: Kirigami.Units.smallSpacing
                Controls.ToolButton {
                    icon.name: "edit-select-all"
                    text: "Select"
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Select tracks (or Ctrl+click)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: selState.active = true
                }
                Controls.ToolButton {
                    id: focusBtn
                    icon.name: page.focusOpen ? "arrow-down" : "arrow-right"
                    text: "Focus"
                    checkable: true
                    checked: page.focusOpen || albumFocus.active
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Focus (Ctrl+G)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: page.focusOpen = !page.focusOpen
                }
                Controls.ToolButton {
                    id: discBtn
                    visible: page.discCount > 1
                    icon.name: "media-optical-audio"
                    text: page.discFilter === 0 ? "All discs" : "Disc " + page.discFilter
                    down: discMenu.visible
                    Accessible.role: Accessible.ButtonMenu
                    onClicked: discMenu.popup(discBtn, 0, discBtn.height)
                    SheetMenu {
                        id: discMenu
                        Controls.MenuItem { text: "All discs"; checkable: true; checked: page.discFilter === 0; onTriggered: page.discFilter = 0 }
                        Repeater {
                            model: page.discCount
                            delegate: Controls.MenuItem {
                                required property int index
                                text: "Disc " + (index + 1)
                                checkable: true
                                checked: page.discFilter === index + 1
                                onTriggered: page.discFilter = index + 1
                            }
                        }
                    }
                }
                Controls.ToolButton {
                    icon.name: page.heartOnly ? "emblem-favorite" : "emblem-favorite-symbolic"
                    icon.color: page.heartOnly ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    text: "Favorites only"
                    display: Controls.AbstractButton.IconOnly
                    checkable: true
                    checked: page.heartOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: page.heartOnly = !page.heartOnly
                }
                Kirigami.SearchField {
                    width: Kirigami.Units.gridUnit * (page.narrow ? 9 : 12)
                    placeholderText: "Filter"
                    text: page.trackFilter
                    onTextEdited: page.trackFilter = text
                }
            }
            AlbumFocus {
                id: albumFocus
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                album: page.a
                visible: page.focusOpen || (active && hiddenCount > 0)
            }
            Repeater {
                id: trackRepeater
                model: page.shownTracks
                delegate: ColumnLayout {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property var track: modelData.t
                    readonly property int disc: Number(track.disc) || 1
                    readonly property bool startsDisc: !!page.a.multiDisc
                        && (index === 0 || (Number(page.shownTracks[index - 1].t.disc) || 1) !== disc)
                    readonly property var discMeta: (page.a.discHeaders || {})[String(disc)] || ({})
                    Layout.fillWidth: true
                    spacing: 0

                    // Disc header: "Disc N" or the disc's own title, its date, "N songs" and the length, the disc cover,
                    // the play button and, for a disc that is an album of its own, "Other versions".
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: Kirigami.Units.largeSpacing
                        Layout.bottomMargin: Kirigami.Units.smallSpacing
                        visible: entry.startsDisc
                        spacing: Kirigami.Units.largeSpacing
                        CoverImage {
                            visible: !!entry.discMeta.image
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                            imageKey: entry.discMeta.image || ""
                            requestSize: 160
                            TapHandler { onTapped: { discCover.imageKey = entry.discMeta.image; discCover.open(); } }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Kirigami.Heading {
                                Layout.fillWidth: true
                                level: 3
                                text: entry.discMeta.title ? entry.discMeta.title : "Disc " + entry.disc
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: [entry.discMeta.date || "", entry.discMeta.tracks ? fmt.songs(entry.discMeta.tracks) : "",
                                       entry.discMeta.lengthSeconds ? fmt.length(entry.discMeta.lengthSeconds) : ""].filter(s => s !== "").join(" · ")
                                visible: text !== ""
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                visible: !!entry.discMeta.memberAlbumKey
                                text: "Other versions"
                                color: Kirigami.Theme.linkColor
                                font: Ui.smallFont
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                TapHandler { onTapped: discVersions.openFor(entry.disc, entry.discMeta.memberAlbumKey) }
                                Accessible.role: Accessible.Link
                            }
                        }
                        Controls.Button {
                            icon.name: "media-playback-start"
                            text: "Play disc"
                            onClicked: Roon.playAlbumDisc(entry.disc, "now")
                        }
                    }
                    TrackRow {
                        Layout.fillWidth: true
                        track: entry.track
                        albumArtists: page.a.artists || []
                        showNumber: !!Roon.showTrackNumbers
                        multiDisc: !!page.a.multiDisc
                        showFormat: !!page.a.mixedFormats
                        context: "albumTrack"
                        menuHint: ({ subtitle: page.a.artist || "", image: page.a.image || "", albumKey: page.a.key || "" })
                        selectable: true
                        selectMode: selState.active
                        picked: selState.isPicked(entry.track.oid)
                        flash: page.highlightKey !== "" && String(entry.track.key || "") === page.highlightKey
                        onActivated: selState.active ? selState.toggle(entry.track.oid, entry.modelData.i) : Roon.playAlbumTrack(entry.modelData.i, "from")
                        onCtrlActivated: selState.toggle(entry.track.oid, entry.modelData.i)
                    }
                    Kirigami.Separator {
                        Layout.fillWidth: true
                        opacity: 0.4
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.largeSpacing
                visible: albumFocus.active && page.shownTracks.length === 0
                text: "No tracks match."
                color: Kirigami.Theme.disabledTextColor
                horizontalAlignment: Text.AlignHCenter
            }
        }

        // ---------------------------------------------------------------- Credits
        AlbumCredits {
            Layout.fillWidth: true
            visible: page.loaded && page.tab === "credits"
            album: page.a
            onOpenPerson: person => { page.creditedPerson = person; credited.open(); }
            onShowTracks: person => page.showCreditedTracks(person)
            onOpenLabel: name => page.openLabel(name)
        }

        // ---------------------------------------------------------------- Versions
        AlbumVersions {
            Layout.fillWidth: true
            visible: page.loaded && page.tab === "versions"
            versions: page.versions
            narrow: page.narrow
            selected: page.versionSel
            onSelectedChanged: page.versionSel = selected
        }

        // ---------------------------------------------------------------- Sections under the list
        AlbumSections {
            Layout.fillWidth: true
            visible: page.loaded
            album: page.a
        }
    }

    // ---------------------------------------------------------------- The scroll ruler of a box set (Roon's right-hand rail)
    Item {
        id: ruler
        parent: page
        readonly property bool show: page.loaded && page.tab === "tracks" && !!page.a.multiDisc && page.discsShown > 1 && !page.narrow
        property int currentDisc: 1
        property bool dragging: false
        property bool scrolling: !!page.flickable && page.flickable.moving
        visible: show
        z: 5
        anchors.right: parent.right
        anchors.rightMargin: Kirigami.Units.gridUnit
        anchors.verticalCenter: parent.verticalCenter
        width: Kirigami.Units.gridUnit * 4
        height: rail.implicitHeight + Kirigami.Units.gridUnit * 2

        function itemOf(disc) {
            for (let i = 0; i < trackRepeater.count; i++) {
                const it = trackRepeater.itemAt(i);
                if (it && it.startsDisc && it.disc === disc)
                    return it;
            }
            return null;
        }
        function jump(disc) {
            const it = itemOf(disc), f = page.flickable;
            if (!it || !f)
                return;
            const y = it.mapToItem(f.contentItem, 0, 0).y;
            f.contentY = Math.max(0, Math.min(f.contentHeight - f.height, y - Kirigami.Units.gridUnit * 2));
            currentDisc = disc;
        }
        function follow() {
            const f = page.flickable;
            if (!f || dragging)
                return;
            let best = 1;
            for (let n = 1; n <= page.discsShown; n++) {
                const it = itemOf(n);
                if (it && it.mapToItem(f.contentItem, 0, 0).y <= f.contentY + Kirigami.Units.gridUnit * 4)
                    best = n;
            }
            currentDisc = best;
        }
        Connections { target: page.flickable; function onContentYChanged() { ruler.follow(); } }

        // The flag with the disc's title and cover while the page scrolls or the rail is dragged.
        Rectangle {
            visible: (ruler.scrolling || ruler.dragging) && ruler.show
            anchors.right: rail.left
            anchors.rightMargin: Kirigami.Units.smallSpacing
            y: rail.y + (ruler.currentDisc - 1) * (rail.implicitHeight / page.discsShown)
            width: flagRow.implicitWidth + Kirigami.Units.largeSpacing * 2
            height: flagRow.implicitHeight + Kirigami.Units.smallSpacing * 2
            radius: Kirigami.Units.cornerRadius
            color: Kirigami.Theme.highlightColor
            RowLayout {
                id: flagRow
                anchors.centerIn: parent
                spacing: Kirigami.Units.smallSpacing
                CoverImage {
                    visible: !!((page.a.discHeaders || {})[String(ruler.currentDisc)] || {}).image
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2
                    imageKey: ((page.a.discHeaders || {})[String(ruler.currentDisc)] || {}).image || ""
                    requestSize: 80
                }
                Controls.Label {
                    text: ((page.a.discHeaders || {})[String(ruler.currentDisc)] || {}).title || "Disc " + ruler.currentDisc
                    color: Kirigami.Theme.highlightedTextColor
                }
            }
        }
        Column {
            id: rail
            anchors.right: parent.right
            anchors.rightMargin: Kirigami.Units.smallSpacing
            anchors.verticalCenter: parent.verticalCenter
            Repeater {
                model: page.discsShown
                delegate: Controls.Label {
                    required property int index
                    width: ruler.width - Kirigami.Units.smallSpacing
                    height: Kirigami.Units.gridUnit * 1.4
                    horizontalAlignment: Text.AlignRight
                    verticalAlignment: Text.AlignVCenter
                    text: "Disc " + (index + 1)
                    font.pointSize: Ui.smallFont.pointSize
                    font.weight: index + 1 === ruler.currentDisc ? Font.Bold : Font.Normal
                    color: index + 1 === ruler.currentDisc ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                    TapHandler { onTapped: ruler.jump(index + 1) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }
}
