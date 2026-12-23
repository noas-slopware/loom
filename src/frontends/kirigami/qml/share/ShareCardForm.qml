import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// The form of Roon's "Share..." image cards (dialog_share_album / _track / _artist, socialshare.broo). Two pages: 1 the content
// (comment, name, what the picture shows), 2 the preview of the picture the Core renders (Roon.shareCard.imageUrl).
// openFor(kind, oid) asks loomd for the card (shareCardOpen), "Next" sends shareCardGenerate with the choices.
// The Imgur upload is not offered: it needs a client id that Loom does not have. "Save image to desktop" saves the
// picture and tells loomd (shareCardShared).
SheetDialog {
    id: root
    property string kind: ""
    property string oid: ""
    property int page: 0
    function openFor(k, o) {
        kind = String(k || "album");
        oid = String(o || "");
        resetForm();
        Roon.muse("shareCardOpen", { kind: kind, oid: oid });
        open();
    }

    // ---- what the card is about -------------------------------------------------------------------------------------
    readonly property var sc: Roon.shareCard || ({})
    readonly property string cardKind: String(sc.kind || kind)
    readonly property string cardOid: String(sc.oid || oid)
    readonly property bool isShow: !!sc.isShow
    // The item's cover and names: the header of the menu the card was chosen from.
    readonly property var hdr: {
        const m = Roon.trackMenu || ({});
        return (m.menu && m.menu.header) ? m.menu.header : ({});
    }
    // The page data of the same item, when it is the one open (its genres, credits and the like); else the card offers less.
    readonly property var alb: (cardKind === "album" && String(Roon.album.oid || "") === cardOid) ? Roon.album : null
    readonly property var trk: cardKind === "track" ? ((Roon.album.tracks || []).find(t => String(t.oid) === cardOid) || null) : null
    readonly property var art: (cardKind === "artist" && !!Roon.artist.name && Roon.artist.name === hdr.title) ? Roon.artist : null
    readonly property var me: (Roon.profiles || []).find(p => p.id === Roon.profileId) || null

    readonly property string artistText: cardKind === "artist" ? (art ? art.name : String(hdr.title || ""))
        : cardKind === "track" ? (trk ? (trk.mainPerformers || []).map(p => p.name).join(", ") : String(hdr.subtitle || ""))
        : (alb ? String(alb.artist || "") : String(hdr.subtitle || ""))
    readonly property string albumText: cardKind === "track" ? (trk ? String(Roon.album.title || "") : "") : (alb ? String(alb.title || "") : String(hdr.title || ""))
    readonly property string trackText: trk ? String(trk.title || "") : String(hdr.title || "")
    readonly property string dateText: alb ? String(alb.date || "") : (trk ? String(trk.performanceDate || "") : "")
    readonly property var genreList: cardKind === "artist" ? ((art && art.genres) || []) : ((alb && alb.genres) || [])
    readonly property int editorial: alb && alb.rating !== undefined ? Number(alb.rating) : -1
    readonly property int yours: alb && alb.profileRating !== undefined ? Number(alb.profileRating) : -1

    // The people a credit can be added from, one entry per role.
    readonly property var creditChoices: {
        const out = [];
        if (cardKind === "album" && alb) {
            for (const c of (alb.credited || []))
                for (const r of ((c.roles && c.roles.length) ? c.roles : [c.role || ""]))
                    out.push({ key: c.oid + "|" + r, oid: String(c.oid), role: r, title: c.name, subtitle: r, image: c.image || "", round: true });
        } else if (cardKind === "track" && trk) {
            const sets = [["mainPerformers", "Performer"], ["ensembles", "Ensemble"], ["conductedBy", "Conductor"], ["composedBy", "Composer"],
                          ["lyricsBy", "Lyricist"], ["arrangedBy", "Arranger"], ["librettistsBy", "Librettist"]];
            for (const s of sets)
                for (const c of (trk[s[0]] || []))
                    if (c.oid)
                        out.push({ key: c.oid + "|" + s[1], oid: String(c.oid), role: s[1], title: c.name, subtitle: s[1], image: c.image || "", round: true });
        }
        return out;
    }
    readonly property var albumChoices: {
        const out = [];
        if (art)
            for (const g of (art.discography || []))
                for (const a of (g.albums || []))
                    out.push({ key: String(a.oid), oid: String(a.oid), title: a.title, subtitle: a.releaseDate || a.date || "", image: a.image || "", round: false });
        return out;
    }
    readonly property var relatedChoices: art ? (art.similar || []).filter(s => !!s.oid).map(s => ({ key: String(s.oid), oid: String(s.oid), title: s.name || s.title, subtitle: "", image: s.image || "", round: true })) : []
    // Roon's artist card has one toggle per statistic ("Share " + header); the facts the artist page carries stand in for them.
    readonly property var statChoices: {
        const out = [];
        if (!art)
            return out;
        if (art.born)
            out.push({ header: "Born", content: art.born });
        if (art.died)
            out.push({ header: "Died", content: art.died });
        if (art.country)
            out.push({ header: "Country", content: art.country });
        if (art.discographyCount)
            out.push({ header: "Releases", content: String(art.discographyCount) });
        return out;
    }

    // ---- the form ---------------------------------------------------------------------------------------------------
    property string comment: ""
    property string author: ""
    property bool shareArtist: true
    property bool shareAlbum: true
    property bool shareTrack: true
    property bool shareDate: false
    property bool shareLocation: false
    property string location: ""
    property bool shareGenres: false
    property var genresOff: []            // genre names switched off
    property bool shareReview: false
    property string ratingMode: "none"
    property int ratingValue: -1
    property var credits: []              // [{oid, role, name}]
    property var lyrics: []               // chosen lines
    property var albums: []               // [{oid, title}]
    property var similar: []              // [{oid, name}]
    property var statsOn: []

    function resetForm() {
        page = 0;
        comment = "";
        author = me ? String(me.name || "") : "";
        shareArtist = true; shareAlbum = true; shareTrack = true; shareDate = false; shareLocation = false; location = "";
        shareGenres = false; genresOff = []; shareReview = false; ratingMode = "none"; ratingValue = -1;
        credits = []; lyrics = []; albums = []; similar = []; statsOn = [];
    }
    function selectedGenres() { return genreList.filter(g => genresOff.indexOf(g) < 0); }
    function buildArgs() {
        const a = { quote: comment, author: author };
        if (cardKind === "artist") {
            a.artistName = shareArtist ? artistText : "";
            a.genres = shareGenres ? selectedGenres() : [];
            a.albums = albums.map(x => x.oid);
            a.similar = similar.map(x => ({ oid: x.oid, role: "" }));
            a.contents = statChoices.filter(s => statsOn.indexOf(s.header) >= 0).map(s => ({ header: s.header, content: s.content }));
        } else if (cardKind === "track") {
            a.artistName = shareArtist ? artistText : "";
            a.albumTitle = shareAlbum ? albumText : "";
            a.trackTitle = shareTrack ? trackText : "";
            a.date = shareDate ? dateText : "";
            a.location = shareLocation ? location : "";
            a.credits = credits.map(c => ({ oid: c.oid, role: c.role }));
            a.lyrics = lyrics;
        } else {
            a.artistName = shareArtist ? artistText : "";
            a.albumTitle = shareAlbum ? albumText : "";
            a.date = isShow && shareDate ? dateText : "";
            a.location = isShow && shareLocation ? location : "";
            if (ratingMode !== "none" && ratingValue > 0)
                a.rating = ratingValue;
            a.credits = credits.map(c => ({ oid: c.oid, role: c.role }));
            a.genres = shareGenres ? selectedGenres() : [];
            a.review = shareReview;
        }
        return a;
    }
    function generate() { Roon.muse("shareCardGenerate", buildArgs()); }
    function next() { page = 1; generate(); }
    function leave() {
        if (page === 1 && sc.generated && !sc.shared)
            leaveConfirm.open();
        else
            close();
    }
    // What a post says about the card: "<title> by <artist>".
    readonly property string postText: {
        const t = cardKind === "artist" ? artistText : cardKind === "track" ? trackText : albumText;
        return cardKind !== "artist" && artistText !== "" && t !== "" ? t + " by " + artistText : (t || artistText);
    }
    function post(service) {
        previewImg.grabToImage(function (res) {
            if (Router.postCard(service, res, root.postText))
                Roon.muse("shareCardShared");
        }, Qt.size(previewImg.implicitWidth, previewImg.implicitHeight));
    }
    function saveImage() {
        const desk = StandardPaths.writableLocation(StandardPaths.DesktopLocation);
        const dir = decodeURIComponent(String(desk).replace(/^file:\/\//, ""));
        const path = dir + "/" + (sc.fileName || "RoonShareImage.png");
        previewImg.grabToImage(function (res) {
            const ok = res.saveToFile(path);
            if (ok)
                Roon.muse("shareCardShared");
            if (Router.window)
                Router.window.showPassiveNotification(ok ? "Saved to " + path : "Couldn't save the image to " + path + ".");
        }, Qt.size(previewImg.implicitWidth, previewImg.implicitHeight));
    }
    function shotLeave() { leaveConfirm.open(); }
    function shotRating() { ratingDlg.openFromCard(); }
    function shotLyrics() { lyricsDlg.openFor(lyrics); }
    function shotFullscreen() { fullscreen.open(); }
    function shotPicker(which) { openPicker(which); }

    function openPicker(which) {
        if (which === "albums")
            picker.openWith(albumChoices, albums.map(x => x.oid), "Share albums");
        else if (which === "related")
            picker.openWith(relatedChoices, similar.map(x => x.oid), "Share related artists");
        else
            picker.openWith(creditChoices, credits.map(c => c.oid + "|" + c.role), "Share credits");
        picker.which = which;
    }

    title: sc.title || "Share"
    preferredWidth: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    showCloseButton: false
    closePolicy: Controls.Popup.NoAutoClose
    onClosed: Roon.muse("shareCardClose")
    footerActions: [
        Kirigami.Action { text: "Next"; icon.name: "go-next"; visible: root.page === 0; enabled: !!root.sc.ready; onTriggered: root.next() },
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok-apply"; visible: root.page === 1; onTriggered: root.leave() },
        Kirigami.Action { text: "Back"; icon.name: "go-previous"; visible: root.page === 1; onTriggered: root.page = 0 },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.leave() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        // ================================================================================== page 1: content
        ColumnLayout {
            visible: root.page === 0
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 28
            spacing: Kirigami.Units.largeSpacing

            RowLayout {
                visible: !!root.hdr.title
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                    imageKey: root.hdr.image || ""
                    round: root.cardKind === "artist"
                    fallbackIcon: root.cardKind === "artist" ? "user" : "media-optical-audio"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Kirigami.Heading { Layout.fillWidth: true; level: 3; text: root.hdr.title || ""; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
                    Controls.Label { Layout.fillWidth: true; visible: !!root.hdr.subtitle; text: root.hdr.subtitle || ""; elide: Text.ElideRight; color: Kirigami.Theme.disabledTextColor }
                }
            }
            Controls.BusyIndicator { visible: !!root.sc.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
            Controls.Label {
                Layout.fillWidth: true
                visible: !!root.sc.failed
                wrapMode: Text.Wrap
                color: Kirigami.Theme.negativeTextColor
                text: "Roon couldn't start a share image for this."
            }

            // Comment
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { text: "Comment"; font.bold: true }
                Controls.TextArea {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                    wrapMode: TextEdit.Wrap
                    text: root.comment
                    placeholderText: root.cardKind === "artist" ? "Say something about this artist!"
                        : root.cardKind === "track" ? "Say something about this track!"
                        : root.isShow ? "Say something about this show!" : "Say something about this album!"
                    onTextChanged: root.comment = text
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.TextField {
                        Layout.fillWidth: true
                        placeholderText: "Your name"
                        text: root.author
                        onTextEdited: root.author = text
                    }
                    Controls.Button {
                        flat: true
                        icon.name: "user"
                        visible: (Roon.profiles || []).length > 1
                        text: "Profile"
                        onClicked: profileMenu.popup()
                        Controls.Menu {
                            id: profileMenu
                            Repeater {
                                model: Roon.profiles || []
                                delegate: Controls.MenuItem {
                                    required property var modelData
                                    text: modelData.name
                                    onTriggered: root.author = modelData.name
                                }
                            }
                        }
                    }
                }
            }

            // Share rating (albums)
            Controls.ItemDelegate {
                visible: root.cardKind === "album"
                Layout.fillWidth: true
                // Its label on the switches' and fields' edge (the item padding put it 9 px in); the hover fill still
                // reaches a smallSpacing past the text.
                leftPadding: 0
                rightPadding: 0
                leftInset: -Kirigami.Units.smallSpacing
                rightInset: -Kirigami.Units.smallSpacing
                onClicked: ratingDlg.openFromCard()
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.Label { Layout.fillWidth: true; text: "Share rating" }
                    StarRating { visible: root.ratingMode !== "none"; readOnly: true; value: Math.max(0, root.ratingValue) }
                    Controls.Label { visible: root.ratingMode === "none"; text: "Don't share rating"; color: Kirigami.Theme.disabledTextColor }
                    Kirigami.Icon { source: "go-next-symbolic"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Kirigami.Units.iconSizes.small }
                }
            }

            // Share artist / album title / track / date / location
            Controls.Switch { leftPadding: 0; visible: root.artistText !== ""; text: "Share artist"; checked: root.shareArtist; onToggled: root.shareArtist = checked }
            Controls.Switch {
                leftPadding: 0   // on the form's edge on phones too (Breeze mobile pads the indicator)
                visible: root.cardKind !== "artist" && root.albumText !== ""
                text: root.isShow ? "Share venue" : (root.cardKind === "track" ? "Share album" : "Share album title")
                checked: root.shareAlbum
                onToggled: root.shareAlbum = checked
            }
            Controls.Switch { leftPadding: 0; visible: root.cardKind === "track" && root.trackText !== ""; text: "Share track"; checked: root.shareTrack; onToggled: root.shareTrack = checked }
            Controls.Switch {
                leftPadding: 0   // on the form's edge on phones too (Breeze mobile pads the indicator)
                visible: (root.cardKind === "track" || root.isShow) && root.dateText !== ""
                text: "Share date"
                checked: root.shareDate
                onToggled: root.shareDate = checked
            }
            ColumnLayout {
                visible: root.cardKind === "track" || root.isShow
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Switch { leftPadding: 0; text: "Share location"; checked: root.shareLocation; onToggled: root.shareLocation = checked }
                Controls.TextField {
                    visible: root.shareLocation
                    Layout.fillWidth: true
                    placeholderText: "Location"
                    text: root.location
                    onTextEdited: root.location = text
                }
            }

            // Share genres (album, artist)
            ColumnLayout {
                visible: root.cardKind !== "track" && root.genreList.length > 0
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Switch { leftPadding: 0; text: "Share genres"; checked: root.shareGenres; onToggled: root.shareGenres = checked }
                Flow {
                    visible: root.shareGenres
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: root.genreList
                        delegate: Kirigami.Chip {
                            required property string modelData
                            text: modelData
                            checkable: true
                            checked: root.genresOff.indexOf(modelData) < 0
                            closable: false
                            onToggled: root.genresOff = checked ? root.genresOff.filter(g => g !== modelData) : root.genresOff.concat([modelData])
                        }
                    }
                }
            }

            // Share Album review
            Controls.Switch { leftPadding: 0; visible: root.cardKind === "album"; text: "Share Album review"; checked: root.shareReview; onToggled: root.shareReview = checked }

            // Artist statistics
            Repeater {
                model: root.cardKind === "artist" ? root.statChoices : []
                delegate: Controls.Switch {
                    leftPadding: 0   // on the form's edge on phones too (Breeze mobile pads the indicator)
                    required property var modelData
                    text: "Share " + modelData.header
                    checked: root.statsOn.indexOf(modelData.header) >= 0
                    onToggled: root.statsOn = checked ? root.statsOn.concat([modelData.header]) : root.statsOn.filter(h => h !== modelData.header)
                }
            }

            // Share credits (album, track)
            ColumnLayout {
                visible: root.cardKind !== "artist" && root.creditChoices.length > 0
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label { Layout.fillWidth: true; text: "Share credits"; font.bold: true }
                    Controls.Button { flat: true; icon.name: "list-add"; text: "Add"; onClicked: root.openPicker("credits") }
                }
                Repeater {
                    model: root.credits
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Controls.Label { Layout.fillWidth: true; text: modelData.name + " (" + modelData.role + ")"; elide: Text.ElideRight }
                        Controls.Button { flat: true; icon.name: "list-remove"; text: "Remove"; onClicked: root.credits = root.credits.filter(c => !(c.oid === modelData.oid && c.role === modelData.role)) }
                    }
                }
            }

            // Share lyrics (track)
            ColumnLayout {
                visible: root.cardKind === "track"
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { text: "Share lyrics"; font.bold: true }
                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.lyrics.length === 0 ? "No lyrics selected" : (root.lyrics.length === 1 ? "1 line" : root.lyrics.length + " lines")
                        color: root.lyrics.length === 0 ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                    }
                    Controls.Button { flat: true; icon.name: "format-text-blockquote"; text: "Choose lyrics"; onClicked: lyricsDlg.openFor(root.lyrics) }
                }
            }

            // Share albums (artist)
            ColumnLayout {
                visible: root.cardKind === "artist" && root.albumChoices.length > 0
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label { Layout.fillWidth: true; text: "Share albums"; font.bold: true }
                    Controls.Button { flat: true; icon.name: "list-add"; text: "Add"; onClicked: root.openPicker("albums") }
                }
                Repeater {
                    model: root.albums
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Controls.Label { Layout.fillWidth: true; text: modelData.title; elide: Text.ElideRight }
                        Controls.Button { flat: true; icon.name: "list-remove"; text: "Remove"; onClicked: root.albums = root.albums.filter(x => x.oid !== modelData.oid) }
                    }
                }
            }

            // Share related artists (artist)
            ColumnLayout {
                visible: root.cardKind === "artist" && root.relatedChoices.length > 0
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label { Layout.fillWidth: true; text: "Share related artists"; font.bold: true }
                    Controls.Button { flat: true; icon.name: "list-add"; text: "Add"; onClicked: root.openPicker("related") }
                }
                Repeater {
                    model: root.similar
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Controls.Label { Layout.fillWidth: true; text: modelData.name; elide: Text.ElideRight }
                        Controls.Button { flat: true; icon.name: "list-remove"; text: "Remove"; onClicked: root.similar = root.similar.filter(x => x.oid !== modelData.oid) }
                    }
                }
            }
        }

        // ================================================================================== page 2: preview
        ColumnLayout {
            visible: root.page === 1
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 28
            spacing: Kirigami.Units.largeSpacing

            Controls.Label { text: "Preview image"; font.bold: true }

            Controls.BusyIndicator { visible: !!root.sc.generating; running: visible; Layout.alignment: Qt.AlignHCenter }

            ColumnLayout {
                visible: !!root.sc.error && !root.sc.generating
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon { source: "dialog-error"; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: Kirigami.Units.iconSizes.large; Layout.preferredHeight: Kirigami.Units.iconSizes.large }
                Controls.Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; font.bold: true; text: "Failed to share image" }
                Controls.Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; color: Kirigami.Theme.disabledTextColor; text: "Check your network connection" }
                Controls.Button { Layout.alignment: Qt.AlignHCenter; icon.name: "view-refresh"; text: "Retry"; onClicked: root.generate() }
            }

            Image {
                id: previewImg
                visible: !!root.sc.imageUrl && !root.sc.generating
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.min(Kirigami.Units.gridUnit * 20, implicitWidth > 0 ? implicitWidth : Kirigami.Units.gridUnit * 20)
                Layout.preferredHeight: implicitWidth > 0 ? Layout.preferredWidth * implicitHeight / implicitWidth : Kirigami.Units.gridUnit * 20
                Layout.maximumHeight: Kirigami.Units.gridUnit * 22
                fillMode: Image.PreserveAspectFit
                source: root.sc.imageUrl || ""
                asynchronous: true
                cache: false
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: fullscreen.open() }
            }

            ColumnLayout {
                visible: !!root.sc.generated
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { text: "How to share on social media:"; font.bold: true }
                RowLayout {
                    Controls.Label { text: "1." }
                    Controls.Button { icon.name: "document-save"; text: "Save image to desktop"; enabled: previewImg.status === Image.Ready; onClicked: root.saveImage() }
                }
                RowLayout {
                    Controls.Label { text: "2." }
                    ShareSites { enabled: previewImg.status === Image.Ready; onChosen: service => root.post(service) }
                    Controls.Label { Layout.fillWidth: true; text: "or any other site"; wrapMode: Text.Wrap }
                }
                RowLayout {
                    Controls.Label { text: "3." }
                    Controls.Label { text: "Share image" }
                }
            }
        }
    }

    // ---- the card's own dialogs ---------------------------------------------------------------------------------------
    ShareRatingPopup {
        id: ratingDlg
        function openFromCard() {
            editorial = root.editorial;
            yours = root.yours;
            mode = root.ratingMode;
            open();
        }
        onChosen: (m, v) => { root.ratingMode = m; root.ratingValue = v; }
    }
    ShareLyricsDialog {
        id: lyricsDlg
        onLinesPicked: lines => root.lyrics = lines
    }
    ShareItemPicker {
        id: picker
        property string which: "credits"
        onPicked: item => {
            if (which === "albums")
                root.albums = root.albums.concat([{ oid: item.oid, title: item.title }]);
            else if (which === "related")
                root.similar = root.similar.concat([{ oid: item.oid, name: item.title }]);
            else
                root.credits = root.credits.concat([{ oid: item.oid, role: item.role, name: item.title }]);
        }
    }
    SheetDialog {
        id: fullscreen
        title: "Preview image"
        preferredWidth: Kirigami.Units.gridUnit * 40
        padding: Kirigami.Units.smallSpacing
        standardButtons: Kirigami.Dialog.Close
        Image {
            width: Kirigami.Units.gridUnit * 36
            height: width * (implicitHeight > 0 ? implicitHeight / implicitWidth : 1)
            fillMode: Image.PreserveAspectFit
            source: root.sc.imageUrl || ""
            asynchronous: true
        }
    }
    SheetDialog {
        id: leaveConfirm
        title: "Confirm"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        footerActions: [
            Kirigami.Action { text: "Yes"; icon.name: "dialog-ok"; onTriggered: { leaveConfirm.close(); root.close(); } },
            Kirigami.Action { text: "No"; icon.name: "dialog-cancel"; onTriggered: leaveConfirm.close() }
        ]
        Controls.Label {
            wrapMode: Text.Wrap
            text: "Are you sure you want to leave without sharing your image?"
        }
    }
}
