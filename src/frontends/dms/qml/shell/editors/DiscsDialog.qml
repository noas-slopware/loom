import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's box-set disc dialogs: dialog_edit_discs ("Discs": the list with "#", "Disc title", "Tracks", "Year" / "Length",
// "Linked album"), dialog_edit_disc ("Disc N": identified or not, "Or edit manually", title, year, artwork, Revert edits) and
// dialog_identify_disc ("Identify disc N of M": suggestions, search, "Use file tag info"). Edits are kept by the album editor and
// go out with its Save (editSave {discs}).
LoomDialog {
    id: root
    property var edits: ({})
    signal edited(int mediaNumber, var edit)
    readonly property var info: Roon.editInfo || ({})
    readonly property var discs: info.discs || []
    property string filter: ""
    property string lastAction: ""
    readonly property var shown: discs.filter(d => filter === "" || (d.displayTitle || "Disc " + d.mediaNumber).toLowerCase().indexOf(filter.toLowerCase()) >= 0)
    readonly property bool noDetails: discs.length > 0 && discs.every(d => !d.title && !d.identified)
    heading: "Discs"
    dialogWidth: 720
    bodySpacing: 2
    function len(s) { s = Math.round(s || 0); const m = Math.floor(s / 60); return m + ":" + (s % 60 < 10 ? "0" : "") + (s % 60); }
    function year(d) { const e = root.edits[d.mediaNumber]; const v = e && e.releaseDate !== undefined ? e.releaseDate : d.releaseDate; return v ? String(v).slice(0, 4) : "—"; }
    function title(d) { const e = root.edits[d.mediaNumber]; return e && e.title !== undefined ? e.title : (d.displayTitle || "Disc " + d.mediaNumber); }
    LineText { width: parent.width; text: ((root.info.header || {}).title || "") + " · " + ((root.info.header || {}).performedBy || ""); font.weight: Style.fontWeightMedium }
    LineText { width: parent.width; text: root.info.discStatus || ""; color: Style.onSurfaceVariant; bottomPadding: Style.spacingS }
    LineText { visible: root.noDetails; width: parent.width; text: "Loom has no per-disc details for this set yet. Open a disc to add a title, year or artwork, or to identify it."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone; bottomPadding: Style.spacingS }
    DSearchField { width: parent.width; placeholderText: "Filter"; onTextEdited: root.filter = text.trim() }
    Row {
        width: parent.width
        topPadding: Style.spacingS
        readonly property var cols: [["#", 0.07], ["Disc title", 0.37], ["Tracks", 0.1], [root.discs.some(d => d.identified) ? "Year" : "Length", 0.1], ["Linked album", 0.3]]
        Repeater { model: parent.cols; delegate: LineText { required property var modelData; width: (root.availableWidth - 40) * modelData[1]; text: modelData[0]; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant } }
    }
    LineText { visible: root.shown.length === 0 && root.filter !== ""; text: "No discs match \"" + root.filter + "\""; color: Style.onSurfaceVariant }
    Repeater {
        model: root.shown
        delegate: ListRow {
            id: dr
            required property var modelData
            required property int index
            readonly property real w: root.availableWidth - 40
            width: root.availableWidth
            height: 56
            first: index === 0
            last: index === root.shown.length - 1
            onClicked: disc.get().begin(dr.modelData)
            Row {
                anchors.verticalCenter: parent.verticalCenter
                LineText { width: dr.w * 0.07; text: dr.modelData.mediaNumber; anchors.verticalCenter: parent.verticalCenter }
                Row { width: dr.w * 0.37; spacing: Style.spacingS; anchors.verticalCenter: parent.verticalCenter
                    CoverArt { width: 36; height: 36; imageKey: dr.modelData.image ? dr.modelData.image.key || "" : ""; requestSize: 72 }
                    LineText { width: parent.width - 44; text: root.title(dr.modelData); anchors.verticalCenter: parent.verticalCenter } }
                LineText { width: dr.w * 0.1; text: dr.modelData.trackCount; anchors.verticalCenter: parent.verticalCenter }
                LineText { width: dr.w * 0.1; text: dr.modelData.identified ? root.year(dr.modelData) : root.len(dr.modelData.lengthSeconds); anchors.verticalCenter: parent.verticalCenter }
                LineText { width: dr.w * 0.3; anchors.verticalCenter: parent.verticalCenter; color: dr.modelData.identified ? Style.onSurface : Style.onSurfaceVariant
                    text: dr.modelData.memberAlbumTitle ? dr.modelData.memberAlbumTitle : dr.modelData.identified ? "An album in your library" : "Not identified" }
            }
            LoomIconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "edit"; tooltipText: "Edit"; buttonSize: 32; onClicked: disc.get().begin(dr.modelData) }
        }
    }
    LineText { topPadding: Style.spacingS; text: root.lastAction !== "" ? root.lastAction : root.shown.length + " of " + root.discs.length + " discs"; color: Style.onSurfaceVariant }
    buttons: [ LoomButton { variant: "filled"; text: "Done"; onClicked: root.close() } ]

    // --- dialog_edit_disc ------------------------------------------------------------------------
    Lazy {
        id: disc
        LoomDialog {
            id: disc
            property var d: ({})
            property var e: ({})
            heading: "Disc " + (d.mediaNumber || "")
            dialogWidth: 520
            function begin(x) { d = x; e = Object.assign({ mediaNumber: x.mediaNumber }, root.edits[x.mediaNumber] || {}); open(); }
            function put(k, v) { const n = Object.assign({}, e); if (v === undefined) delete n[k]; else n[k] = v; e = n; }
            LineText { visible: !!disc.d.identified; width: parent.width; text: "Identified as " + (disc.d.memberAlbumTitle || "An album in your library"); font.weight: Style.fontWeightMedium }
            Column {
                visible: !disc.d.identified
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Not identified"; font.weight: Style.fontWeightMedium }
                LineText { width: parent.width; text: "Match this disc to an album to fill in title, year and artwork."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                LoomButton { variant: "tonal"; iconName: "manage_search"; text: "Identify disc"; buttonHeight: Style.buttonHeightXS; onClicked: ident.get().begin(disc.d) }
            }
            LineText { text: "Or edit manually"; color: Style.onSurfaceVariant; topPadding: Style.spacingS }
            LoomTextField { width: parent.width; labelText: "Disc title"; text: disc.e.title !== undefined ? disc.e.title : (disc.d.title || ""); onEdited: disc.put("title", text) }
            LoomTextField { width: 120; labelText: "Release date"; placeholderText: "YYYY"; inputMethodHints: Qt.ImhDigitsOnly; text: disc.e.releaseDate !== undefined ? disc.e.releaseDate : String(disc.d.releaseDate || "").slice(0, 4); onEdited: disc.put("releaseDate", text.trim()) }
            LayeredField {
                visible: !!disc.d.artwork
                width: parent.width
                unit: Object.assign({ label: "Disc artwork" }, disc.d.artwork || {})
                entry: disc.e.artwork
                onChanged: en => disc.put("artwork", en)
                onAddImage: discImage.get().open()
            }
            buttons: [
                LoomButton { id: dRev; variant: "text"; text: "Revert edits..."; onClicked: discRevert.get().begin([{ key: "title", label: "Title" }, { key: "year", label: "Year" }, { key: "artwork", label: "Artwork" }]) },
                Item { width: Math.max(0, disc.availableWidth - dRev.width - dCancel.width - dSave.width - Style.spacingS * 3); height: 1 },
                LoomButton { id: dCancel; variant: "text"; text: "Cancel"; onClicked: disc.close() },
                LoomButton { id: dSave; variant: "filled"; text: "Save"; onClicked: { root.edited(disc.d.mediaNumber, disc.e); root.lastAction = ""; disc.close(); } }
            ]
            Lazy {
                id: discRevert
                RevertDialog {
                    warning: disc.d.memberAlbumTitle ? "Reverting the title also removes the link to " + disc.d.memberAlbumTitle + ", and the year and artwork that came from it." : ""
                    onReverted: keys => {
                        const n = { mediaNumber: disc.d.mediaNumber };
                        if (keys.indexOf("title") >= 0) { n.title = ""; if (disc.d.identified) n.link = "revert"; }
                        if (keys.indexOf("year") >= 0) n.releaseDate = "";
                        if (keys.indexOf("artwork") >= 0) n.artwork = { pref: "meta" };
                        root.edited(disc.d.mediaNumber, n);
                        disc.close();
                    }
                }
            }
            Lazy { id: discImage; ImageAddDialog { onChosen: up => disc.put("artwork", { pref: "edit", upload: up }) } }
        }
    }

    // --- dialog_identify_disc ----------------------------------------------------------------------
    Lazy {
        id: ident
        LoomDialog {
            id: ident
            property var d: ({})
            readonly property var idf: Roon.identify || ({})
            readonly property bool mine: idf.mode === "disc"
            readonly property var rows: mine ? (idf.showingResults ? idf.results || [] : idf.suggestions || []) : []
            heading: mine && idf.title ? idf.title : "Identify disc " + (d.mediaNumber || "") + " of " + root.discs.length
            dialogWidth: 640
            bodySpacing: Style.spacingS
            function begin(x) { d = x; Roon.muse("discIdentifyStart", { mediaNumber: x.mediaNumber }); open(); }
            function pick(r) {
                if (r.isSet) { root.edited(d.mediaNumber, { mediaNumber: d.mediaNumber, link: "deny" }); root.lastAction = "Disc " + d.mediaNumber + " left as it is"; }
                else { root.edited(d.mediaNumber, { mediaNumber: d.mediaNumber, link: "identify", memberAlbumId: r.linkId }); root.lastAction = "Disc " + d.mediaNumber + " identified as " + r.title; }
                ident.close(); disc.item?.close();
            }
            onClosed: Roon.muse("identifyClear")
            LineText { width: parent.width; text: ident.idf.text || ""; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            Row {
                width: parent.width
                spacing: Style.spacingS
                LoomTextField { id: dArtist; width: (parent.width - dGo.width - Style.spacingS * 2) / 2; labelText: "Artist"; text: ident.idf.artistHint || ""; onAccepted: dGo.clicked() }
                LoomTextField { id: dAlbum; width: (parent.width - dGo.width - Style.spacingS * 2) / 2; labelText: "Album"; text: ident.idf.albumHint || ""; onAccepted: dGo.clicked() }
                LoomIconButton { id: dGo; anchors.verticalCenter: parent.verticalCenter; iconName: "search"; tooltipText: "Search"; onClicked: Roon.muse("discIdentifySearch", { album: dAlbum.text, artist: dArtist.text }) }
            }
            Row {
                spacing: Style.spacingS
                LineText { text: "Use file tag info"; anchors.verticalCenter: parent.verticalCenter }
                DToggle { checked: !!ident.idf.useFileTags; onToggled: on => Roon.muse("discIdentifyUseFileTags", { on: on }) }
                LineText { text: ident.idf.useFileTags ? "Yes" : "No"; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            }
            Row {
                spacing: Style.spacingS
                LineText { text: ident.idf.showingResults ? "Search results" : ident.idf.noSuggestions ? "No albums match this disc's track layout" : "Suggested from this disc's track layout"; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                LinkText { visible: !!ident.idf.showingResults; text: "Back to suggestions"; color: Style.primary; onActivated: Roon.muse("discIdentifyBack") }
            }
            LineText { visible: !!ident.idf.error; text: ident.idf.error === "search" ? "The search failed." : "Couldn't look up suggestions"; color: Style.error }
            EmptyState { compact: true; visible: ident.mine && ident.rows.length === 0 && !!ident.idf.showingResults; width: parent.width; icon: "search_off"; text: "No albums found. Try fewer words." }
            Repeater {
                model: ident.rows
                delegate: ListRow {
                    id: sr
                    required property var modelData
                    required property int index
                    width: ident.availableWidth
                    height: srCol.implicitHeight + Style.spacingM * 2
                    first: index === 0
                    last: index === ident.rows.length - 1
                    interactive: !sr.modelData.linkedElsewhere
                    opacity: sr.modelData.linkedElsewhere ? 0.5 : 1
                    onClicked: ident.pick(sr.modelData)
                    CoverArt { id: sc; visible: !sr.modelData.isSet; width: 40; height: 40; imageKey: sr.modelData.image || ""; requestSize: 80; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        id: srCol
                        anchors.left: sr.modelData.isSet ? parent.left : sc.right; anchors.leftMargin: sr.modelData.isSet ? 0 : Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: sr.modelData.isSet ? "This is the set you are editing. Choosing it leaves the disc as \"Disc " + ident.d.mediaNumber + "\"." : (sr.modelData.title || ""); wrapMode: Text.WordWrap; elide: Text.ElideNone }
                        LineText { visible: !sr.modelData.isSet; width: parent.width; text: [sr.modelData.performedBy, sr.modelData.year].filter(x => !!x).join(" · "); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                        LineText { visible: !!sr.modelData.linkedElsewhere; text: "Already linked to another disc in this set."; color: Style.error; font.pixelSize: Style.fontSizeSmall }
                    }
                }
            }
            LineText { visible: ident.mine && ident.rows.length === 0 && !ident.idf.showingResults; width: parent.width; text: "Search by artist and album above, or leave the disc as \"Disc " + ident.d.mediaNumber + "\"."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [
                LoomButton { variant: "text"; text: "Edit manually instead"; onClicked: ident.close() },
                LoomButton { variant: "text"; text: "Cancel"; onClicked: { ident.close(); disc.item?.close(); } }
            ]
        }
    }
    function hook(h) { if (h === "disc" && discs.length) disc.get().begin(discs[0]); else if (h === "identify" && discs.length) { disc.get().begin(discs[0]); ident.get().begin(discs[0]); } }
}
