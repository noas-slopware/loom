import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's image share cards (socialshare.broo dialog_share_album / _track / _artist): page 1 the card's content ("Comment",
// "Your name", the rating line, genres, artist, album or venue, credits, review, lyrics, albums, related artists), page 2 the
// preview the Core renders (shareCardGenerate -> shareCard.imageUrl) and "How to share on social media:" with "Save image to
// desktop". Opened from an item menu's "Share..." when the Core has no link sharing.
LoomDialog {
    id: root
    readonly property var sc: Roon.shareCard || ({})
    property string kind: "album"
    property string oid: ""
    property var ctx: ({})          // the album / artist / track the card is for (the frontend's own props)
    property int page: 1
    property bool shared: false
    property string comment: ""
    property string author: ""
    property string rating: "none"  // "editorial" | "yours" | "none"
    property bool shareGenres: true
    property bool shareArtist: true
    property bool shareAlbum: true
    property bool shareTrack: true
    property bool shareDate: true
    property bool shareLocation: true
    property bool shareReview: false
    property var credits: []        // [{oid, name, role}]
    property var lyrics: []
    property var albums: []         // [{oid, title, image}]
    property var similar: []        // [{oid, name, image}]
    readonly property bool isShow: !!sc.isShow
    // Whom the item is by: the page's own artist, or the name under the item's title in its menu (`by`).
    readonly property string postText: kind === "artist" ? ctx.name || ctx.title || "" : Ui.titleBy(ctx.title || ctx.albumTitle || "", ctx.artist || ctx.by || "")
    heading: sc.title || (kind === "artist" ? "Share artist" : kind === "track" ? "Share track" : "Share album")
    dialogWidth: 600
    closePolicy: Popup.NoAutoClose
    function begin(k, o, c) {
        kind = k; oid = String(o); ctx = c || ({}); page = 1; shared = false; comment = ""; rating = "none";
        author = ((Roon.profiles || []).find(p => p.id === Roon.profileId) || {}).name || "";
        credits = []; lyrics = []; albums = []; similar = [];
        Roon.muse("shareCardOpen", { kind: k, oid: String(o) });
        open();
    }
    function generate() {
        const a = { quote: comment.trim(), author: author.trim() };
        if (shareArtist) a.artistName = ctx.artist || (kind === "artist" ? ctx.name || ctx.title : ctx.by) || "";
        if (kind !== "artist" && shareAlbum) a.albumTitle = ctx.albumTitle || ctx.title || "";
        if (kind === "track" && shareTrack) a.trackTitle = ctx.title || "";
        if (shareDate && ctx.date) a.date = ctx.date;
        if (isShow && shareLocation && ctx.location) a.location = ctx.location;
        if (rating === "editorial" && ctx.rating > 0) a.rating = ctx.rating;
        else if (rating === "yours" && ctx.profileRating > 0) a.rating = ctx.profileRating;
        if (shareGenres) a.genres = (ctx.genres || []).map(g => g.name || g);
        if (kind === "album") a.review = shareReview;
        a.credits = credits.map(c => ({ oid: c.oid, role: c.role }));
        if (kind === "track") a.lyrics = lyrics;
        if (kind === "artist") { a.albums = albums.map(x => x.oid); a.similar = similar.map(x => ({ oid: x.oid, role: "" })); }
        Roon.muse("shareCardGenerate", a);
        page = 2;
    }
    function leave() { if (page === 2 && !shared) leaveAsk.get().open(); else close(); }
    onClosed: Roon.muse("shareCardClose")
    Connections {
        target: Tools
        function onSaved(path, ok) { if (!root.visible) return; savedText.text = ok ? path : "Failed to share image"; if (ok) { root.shared = true; Roon.muse("shareCardShared"); } }
    }
    component Toggle: Item {
        id: tg
        property string text
        property bool on
        signal flipped(bool v)
        width: parent ? parent.width : 0
        height: 40
        LineText { anchors.verticalCenter: parent.verticalCenter; text: tg.text }
        DToggle { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: tg.on; onToggled: v => tg.flipped(v) }
    }

    // --- page 1 -----------------------------------------------------------------------------------
    Column {
        visible: root.page === 1
        width: parent.width
        spacing: Style.spacingS
        LoadingState { compact: true; visible: !!root.sc.loading; width: parent.width }
        LineText { visible: !!root.sc.error; width: parent.width; text: root.sc.error || ""; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LoomTextField { width: parent.width; labelText: "Comment"; placeholderText: "Say something about this " + (root.isShow ? "show" : root.kind) + "!"; text: root.comment; onEdited: root.comment = text }
        LoomTextField { width: parent.width; labelText: "Your name"; text: root.author; onEdited: root.author = text }
        // share_rating_popup
        Row {
            visible: root.kind !== "artist"
            spacing: Style.spacingS
            LineText { text: "Share rating"; anchors.verticalCenter: parent.verticalCenter }
            ChoiceField {
                fieldWidth: 220
                options: [{ value: "editorial", label: "Editorial rating" }, { value: "yours", label: "Your rating" }, { value: "none", label: "Do not show rating" }]
                value: root.rating
                placeholder: "Don't share rating"
                onChoose: v => root.rating = v
            }
        }
        Toggle { text: "Share genres"; on: root.shareGenres; onFlipped: v => root.shareGenres = v; visible: root.kind !== "track" }
        Toggle { text: "Share artist"; on: root.shareArtist; onFlipped: v => root.shareArtist = v }
        Toggle { visible: root.kind !== "artist"; text: root.isShow ? "Share venue" : root.kind === "track" ? "Share album" : "Share album title"; on: root.shareAlbum; onFlipped: v => root.shareAlbum = v }
        Toggle { visible: root.kind === "track"; text: "Share track"; on: root.shareTrack; onFlipped: v => root.shareTrack = v }
        Toggle { visible: root.kind === "track" && root.isShow; text: "Share date"; on: root.shareDate; onFlipped: v => root.shareDate = v }
        Toggle { visible: root.isShow; text: "Share location"; on: root.shareLocation; onFlipped: v => root.shareLocation = v }
        Toggle { visible: root.kind === "album"; text: "Share Album review"; on: root.shareReview; onFlipped: v => root.shareReview = v }
        // Credits, albums, related artists: chips with Remove, "Add" opens the list to pick from.
        component PickSection: Column {
            id: ps
            property string title
            property var items: []
            property var pool: []
            property string nameKey: "name"
            signal add(var x)
            signal remove(var x)
            width: parent ? parent.width : 0
            spacing: Style.spacingXS
            visible: pool.length > 0
            Row {
                spacing: Style.spacingS
                LineText { text: ps.title; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                LoomButton { variant: "text"; iconName: "add"; text: "Add"; buttonHeight: Style.buttonHeightXS; onClicked: pickMenu.open()
                    ActionMenu { id: pickMenu; y: parent.height + 2
                        items: (ps.pool || []).map((x, i) => ({ text: x[ps.nameKey] + (x.role ? " (" + x.role + ")" : ""), action: String(i) }))
                        onTriggered: a => ps.add(ps.pool[parseInt(a)]) } }
            }
            Flow {
                width: parent.width
                spacing: Style.spacingXS
                Repeater { model: ps.items; delegate: LoomChip { required property var modelData; text: modelData[ps.nameKey] + (modelData.role ? " (" + modelData.role + ")" : ""); removable: true; onRemoved: ps.remove(modelData) } }
            }
        }
        PickSection {
            visible: root.kind !== "artist" && pool.length > 0
            title: "Share credits"
            items: root.credits
            pool: (Array.isArray(root.ctx.credited) ? root.ctx.credited : []).reduce((acc, c) => acc.concat((c.roles || [c.role]).map(r => ({ oid: c.oid, name: c.name, role: r }))), [])
            onAdd: x => root.credits = root.credits.concat([x])
            onRemove: x => root.credits = root.credits.filter(c => !(c.oid === x.oid && c.role === x.role))
        }
        PickSection {
            visible: root.kind === "artist" && pool.length > 0
            title: "Share albums"; nameKey: "title"
            items: root.albums
            pool: (Array.isArray(root.ctx.discography) ? root.ctx.discography : []).reduce((acc, s) => acc.concat(s.albums || []), []).slice(0, 60)
            onAdd: x => root.albums = root.albums.concat([x])
            onRemove: x => root.albums = root.albums.filter(c => c.oid !== x.oid)
        }
        PickSection {
            visible: root.kind === "artist" && pool.length > 0
            title: "Share related artists"
            items: root.similar
            pool: root.ctx.similar || []
            onAdd: x => root.similar = root.similar.concat([x])
            onRemove: x => root.similar = root.similar.filter(c => c.oid !== x.oid)
        }
        // Track lyrics (dialog_share_track_lyrics).
        Row {
            visible: root.kind === "track"
            spacing: Style.spacingS
            LineText { text: "Share lyrics"; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
            LineText { text: root.lyrics.length ? root.lyrics.length + " lines" : "No lyrics selected"; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            LoomButton { variant: "text"; text: "Choose lyrics"; buttonHeight: Style.buttonHeightXS; onClicked: { Roon.muse("shareCardLyrics"); lyricsDlg.get().picked = root.lyrics.slice(); lyricsDlg.get().open(); } }
        }
    }

    // --- page 2 -----------------------------------------------------------------------------------
    Column {
        visible: root.page === 2
        width: parent.width
        spacing: Style.spacingS
        LineText { text: "Preview image"; font.weight: Style.fontWeightMedium }
        Rectangle {
            width: parent.width; height: 320
            radius: Style.cornerRadiusM; color: Style.hostChipSurface
            Image { id: preview; anchors.fill: parent; anchors.margins: Style.spacingS; fillMode: Image.PreserveAspectFit; source: root.sc.imageUrl || ""; asynchronous: true }
            LineText { anchors.centerIn: parent; visible: preview.status !== Image.Ready; text: root.sc.generating ? "Generating" : root.sc.error ? "Failed to share image" : "Preview image"; color: Style.onSurfaceVariant }
        }
        LineText { text: "How to share on social media:"; font.weight: Style.fontWeightMedium }
        Row {
            spacing: Style.spacingS
            LineText { text: "1."; anchors.verticalCenter: parent.verticalCenter }
            LoomButton { variant: "tonal"; iconName: "download"; text: "Save image to desktop"; buttonHeight: Style.buttonHeightXS; enabled: !!root.sc.imageUrl; onClicked: Tools.saveUrl(root.sc.imageUrl, root.sc.fileName || "RoonShareImage.png") }
        }
        LineText { id: savedText; visible: text !== ""; leftPadding: Style.spacingL; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
        Flow {
            width: parent.width
            spacing: Style.spacingS
            LineText { text: "2."; height: Style.buttonHeightXS }
            ShareSites {
                buttonHeight: Style.buttonHeightXS
                enabled: !!root.sc.imageUrl
                onShare: site => Ui.shareCard(site, root.postText, done => Tools.copyImageUrl(root.sc.imageUrl, done),
                                              () => { root.shared = true; Roon.muse("shareCardShared"); })
            }
            LineText { text: "or any other site"; height: Style.buttonHeightXS }
        }
        LineText { text: "3.  Share image" }
    }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.leave() },
        LoomButton { visible: root.page === 2; variant: "text"; text: "Back"; onClicked: root.page = 1 },
        LoomButton { visible: root.page === 1; variant: "filled"; text: "Next"; enabled: !!root.sc.ready; onClicked: root.generate() },
        LoomButton { visible: root.page === 2; variant: "filled"; text: "Done"; onClicked: root.leave() }
    ]
    Lazy { id: leaveAsk; ConfirmDialog { heading: "Confirm"; message: "Are you sure you want to leave without sharing your image?"; confirmText: "Yes"; cancelText: "No"; onConfirmed: root.close() } }
    // dialog_share_track_lyrics: "Choose up to 8 lyrics", numbered picks.
    Lazy {
        id: lyricsDlg
        LoomDialog {
            id: lyricsDlg
            property var picked: []
            heading: "Choose up to 8 lyrics"
            bodySpacing: 2
            Repeater {
                model: root.sc.lyricsLines || []
                delegate: ListRow {
                    required property string modelData
                    readonly property int pos: lyricsDlg.picked.indexOf(modelData)
                    width: lyricsDlg.availableWidth
                    height: 40
                    selected: pos >= 0
                    onClicked: { if (pos >= 0) lyricsDlg.picked = lyricsDlg.picked.filter(l => l !== modelData); else if (lyricsDlg.picked.length < 8) lyricsDlg.picked = lyricsDlg.picked.concat([modelData]); }
                    LineText { anchors.verticalCenter: parent.verticalCenter; text: (parent.pos >= 0 ? (parent.pos + 1) + ".  " : "") + modelData }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: lyricsDlg.close() }, LoomButton { variant: "filled"; text: "Continue"; onClicked: { root.lyrics = lyricsDlg.picked; lyricsDlg.close(); } } ]
        }
    }
}
