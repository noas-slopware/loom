import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Album editor / Track editor (docs: Library edits > Metadata editors). openFor(kind, oid) sends
// editLoad; the fields come from the `editInfo` prop. Every text field is a layered value: typing makes it an
// edit ("edit"), "Prefer file data" picks the file's layer over Roon's metadata ("file" / "meta"). Save sends
// editSave with only the fields that changed; "Revert edits" (confirmed) sends every field back to its layer.
// Closing sends editClear.
DDialog {
    id: root
    property string kind: "album"
    property string oid
    readonly property var info: Roon.editInfo || ({})
    readonly property bool ready: info.oid === oid && info.loading === false && !info.failed
    readonly property bool failed: info.oid === oid && !!info.failed
    readonly property bool isAlbum: kind === "album"
    readonly property var header: info.header || ({})
    heading: (isAlbum ? "Album editor" : "Track editor")
    dialogWidth: 560

    // Draft: key -> {pref, value} for the layered fields; genres, hidden, pick on their own.
    property var draft: ({})
    property var draftGenres: []
    property bool draftHidden: false
    property bool draftPick: false
    property var initial: ({})
    property string genreText: ""
    property bool confirmRevert: false
    readonly property var textKeys: isAlbum ? ["title", "version", "originalReleaseDate", "releaseDate"] : ["title", "performanceStartDate", "performanceEndDate"]
    readonly property var dateKeys: ["originalReleaseDate", "releaseDate", "performanceStartDate", "performanceEndDate"]
    readonly property var labels: ({ title: "Title", version: "Version", originalReleaseDate: "Original release date", releaseDate: "Release date",
                                     performanceStartDate: "Recording start date", performanceEndDate: "Recording end date" })

    function openFor(k, o) {
        kind = k;
        oid = String(o);
        draft = ({}); initial = ({}); confirmRevert = false; genreText = "";
        Roon.muse("editLoad", { kind: k, oid: String(o) });
        if (k === "album") Roon.loadList("genres");
        open();
    }
    function load() {
        const d = {}, ini = {};
        for (const k of textKeys) {
            const u = info[k];
            if (!u) continue;
            d[k] = { pref: u.preference || "meta", value: u.value === null || u.value === undefined ? "" : String(u.value) };
            ini[k] = { pref: d[k].pref, value: d[k].value };
        }
        draft = d; initial = ini;
        draftGenres = info.genres ? (info.genres.values || []).slice() : [];
        initial.genres = draftGenres.slice();
        draftHidden = info.hidden ? !!info.hidden.value : false;
        draftPick = info.pick ? !!info.pick.value : false;
        initial.hidden = draftHidden; initial.pick = draftPick;
    }
    onReadyChanged: if (ready) load()
    onClosed: { Roon.muse("editClear", {}); confirmRevert = false; }

    function setText(k, t) {
        const d = Object.assign({}, draft);
        d[k] = { pref: "edit", value: t };
        draft = d;
    }
    function setPrefer(k, file) {
        const u = info[k] || {}, d = Object.assign({}, draft);
        const v = file ? u.file : u.meta;
        d[k] = { pref: file ? "file" : "meta", value: v === null || v === undefined ? "" : String(v) };
        draft = d;
    }
    function validDate(t) { return t.trim() === "" || /^\s*\d{4}(-\d{1,2}(-\d{1,2})?)?\s*$/.test(t); }
    readonly property bool valid: {
        if (!ready || !draft.title) return false;
        if (draft.title.value.trim() === "") return false;
        for (const k of dateKeys)
            if (draft[k] && !validDate(draft[k].value)) return false;
        return true;
    }
    function changedFields() {
        const f = {};
        for (const k of textKeys) {
            if (!draft[k] || !initial[k]) continue;
            if (draft[k].pref !== initial[k].pref || draft[k].value !== initial[k].value)
                f[k] = draft[k].pref === "edit" ? { pref: "edit", value: draft[k].value.trim() } : { pref: draft[k].pref, value: draft[k].value };
        }
        if (isAlbum && JSON.stringify(draftGenres) !== JSON.stringify(initial.genres))
            f.genres = { values: draftGenres };
        if (draftHidden !== initial.hidden) f.hidden = draftHidden;
        if (draftPick !== initial.pick) f.pick = { pref: "edit", value: draftPick };
        return f;
    }
    readonly property bool dirty: ready && Object.keys(changedFields()).length > 0
    // Any layer that holds an edit: Revert edits only shows then.
    readonly property bool hasEdits: {
        if (!ready) return false;
        for (const k of textKeys) if (info[k] && info[k].hasEdit) return true;
        return (info.genres && info.genres.hasEdit) || (info.pick && info.pick.hasEdit) || (info.hidden && info.hidden.hasEdit) || false;
    }
    function save() {
        if (!valid) return;
        const f = changedFields();
        if (Object.keys(f).length > 0)
            Roon.muse("editSave", { kind: kind, oid: oid, fields: f });
        close();
    }
    function revert() {
        const f = {};
        for (const k of textKeys) {
            const u = info[k];
            if (u && u.hasEdit) f[k] = { pref: u.hasMeta ? "meta" : "file" };
        }
        if (isAlbum && info.genres && info.genres.hasEdit) {
            const g = info.genres, all = (g.meta || []).slice();
            for (const s of (g.file || [])) if (all.indexOf(s) < 0) all.push(s);
            f.genres = { values: all };
        }
        if (info.pick && info.pick.hasEdit) f.pick = { pref: info.pick.hasMeta ? "meta" : "file" };
        if (info.hidden && info.hidden.hasEdit) f.hidden = false;
        Roon.muse("editSave", { kind: kind, oid: oid, fields: f });
        close();
    }

    // What the header says it is about.
    StyledText {
        width: parent.width
        visible: root.ready
        text: [root.header.title || "", root.header.performedBy || ""].filter(x => x !== "").join(" · ")
        color: Theme.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    StyledText {
        visible: !root.ready && !root.failed
        text: "Loading…"
        color: Theme.onSurfaceVariant
    }
    StyledText {
        visible: root.failed
        width: parent.width
        text: "Roon didn't send the editor."
        color: Theme.error
    }

    // Layered text fields.
    Repeater {
        model: root.ready ? root.textKeys : []
        delegate: Column {
            id: fld
            required property string modelData
            readonly property var unit: root.info[modelData] || ({})
            readonly property var d: root.draft[modelData] || ({ pref: "meta", value: "" })
            readonly property bool isDate: root.dateKeys.indexOf(modelData) >= 0
            width: parent.width
            spacing: 2
            StyledText { text: root.labels[fld.modelData]; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            DTextField {
                width: parent.width
                text: fld.d.value
                placeholder: fld.isDate ? "YYYY-MM-DD" : ""
                error: fld.isDate ? !root.validDate(fld.d.value) : (fld.modelData === "title" && fld.d.value.trim() === "")
                onEdited: root.setText(fld.modelData, inputItem.text)
            }
            // Roon's "Prefer file data": only when both the file and Roon's database have a value.
            DCheck {
                width: parent.width
                visible: fld.unit.hasFile && fld.unit.hasMeta
                text: "Prefer file data"
                detail: fld.d.pref === "edit" ? "Edited." : ""
                checked: fld.d.pref === "file"
                onToggled: on => root.setPrefer(fld.modelData, on)
            }
        }
    }

    // Genres (albums): chips with ×, "Search for genre".
    Column {
        visible: root.ready && root.isAlbum
        width: parent.width
        spacing: Ui.spacingXS
        StyledText { text: "Genres"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            Repeater {
                model: root.draftGenres
                delegate: DChip {
                    required property string modelData
                    text: modelData
                    selected: true
                    removable: true
                    onClicked: root.draftGenres = root.draftGenres.filter(g => g !== modelData)
                    onRemoved: root.draftGenres = root.draftGenres.filter(g => g !== modelData)
                }
            }
        }
        Row {
            width: parent.width
            spacing: Ui.spacingS
            DTextField {
                id: genreField
                width: parent.width - addGenre.width - Ui.spacingS
                placeholder: "Search for genre"
                text: root.genreText
                onEdited: root.genreText = inputItem.text
                onAccepted: root.addGenre(text)
            }
            DButton { id: addGenre; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; text: "Add"; enabled: root.genreText.trim() !== ""; onClicked: root.addGenre(root.genreText) }
        }
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            visible: root.genreText.trim() !== ""
            Repeater {
                model: root.genreSuggestions
                delegate: DChip { required property string modelData; text: modelData; onClicked: root.addGenre(modelData) }
            }
        }
    }
    readonly property var genreSuggestions: {
        const q = genreText.trim().toLowerCase(), rows = Roon.list("genres"), out = [];
        if (q === "" || !rows) return out;
        for (let i = 0; i < rows.count && out.length < 6; i++) {
            const t = rows.get(i).title || "";
            if (t.toLowerCase().indexOf(q) >= 0 && draftGenres.indexOf(t) < 0) out.push(t);
        }
        return out;
    }
    function addGenre(t) {
        const g = t.trim();
        if (g === "") return;
        if (draftGenres.indexOf(g) < 0) draftGenres = draftGenres.concat([g]);
        genreText = "";
    }

    // Roon's "Visibility in Roon": hide or unhide, with Roon's text. It is saved with the other edits.
    StyledText {
        visible: root.ready
        text: "Visibility in Roon"
        font.pixelSize: Ui.fontSizeSmall
        font.weight: Ui.fontWeightMedium
        color: Theme.onSurfaceVariant
    }
    Row {
        visible: root.ready
        width: parent.width
        StyledText { width: parent.width - hideSwitch.width; anchors.verticalCenter: parent.verticalCenter; text: root.isAlbum ? "Hidden album" : "Hidden track" }
        DToggle { id: hideSwitch; checked: root.draftHidden; onToggled: on => root.draftHidden = on }
    }
    StyledText {
        visible: root.ready
        width: parent.width
        text: root.isAlbum ? "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings."
                           : "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings."
        color: Theme.onSurfaceVariant
        font.pixelSize: Ui.fontSizeSmall
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    Row {
        visible: root.ready
        width: parent.width
        StyledText { width: parent.width - pickSwitch.width; anchors.verticalCenter: parent.verticalCenter; text: "Pick" }
        DToggle { id: pickSwitch; checked: root.draftPick; onToggled: on => root.draftPick = on }
    }

    // Screenshot hook: each "Your file" button once (the mock log shows the calls), Delete last.
    function shotFile() {
        for (let i = 0; i < fileOps.count; i++) fileOps.itemAt(i).children[0].clicked();
        deleteBtn.clicked();
    }
    // Roon's "Your file" (local files only: the file layer has a title): rescan, re-identify, re-analyze and delete, each with
    // Roon's text. They act at once on this album or track, not on the draft.
    Column {
        id: yourFile
        visible: root.ready && !!(root.info.title && root.info.title.hasFile)
        width: parent.width
        spacing: Ui.spacingS
        StyledText { text: "Your file"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
        Repeater {
            id: fileOps
            model: [
                { op: "libReScan", icon: "refresh", album: "Rescan album", track: "Rescan track",
                  albumText: "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album.",
                  trackText: "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder." },
                { op: "libReIdentify", icon: "manage_search", album: "Re-identify album", track: "Re-identify track",
                  albumText: "Tries to match these albums to Roon's database, just like a new import. This will not affect any edits you've made previously.",
                  trackText: "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously." },
                { op: "libReAnalyze", icon: "graphic_eq", album: "Re-analyze album", track: "Re-analyze track",
                  albumText: "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.",
                  trackText: "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." }
            ]
            delegate: Column {
                id: fileOp
                required property var modelData
                width: yourFile.width
                spacing: 2
                DButton {
                    variant: "tonal"
                    buttonHeight: Ui.buttonHeightS
                    iconName: fileOp.modelData.icon
                    text: root.isAlbum ? fileOp.modelData.album : fileOp.modelData.track
                    onClicked: Roon.muse(fileOp.modelData.op, { kind: root.kind, oids: [root.oid] })
                }
                StyledText {
                    width: parent.width
                    text: root.isAlbum ? fileOp.modelData.albumText : fileOp.modelData.trackText
                    color: Theme.onSurfaceVariant
                    font.pixelSize: Ui.fontSizeSmall
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }
        }
        // The delete flow's own dialogs take it from here (Roon: Edit > Options > "Delete track" / "Delete album").
        DButton {
            id: deleteBtn
            variant: "text"
            buttonHeight: Ui.buttonHeightS
            iconName: "delete_forever"
            text: root.isAlbum ? "Delete album" : "Delete track"
            onClicked: { const k = root.kind, o = root.oid; root.close(); Roon.requestRemoveFromLibrary(k, o); }
        }
        StyledText {
            width: parent.width
            text: "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Roon library."
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
    }
    StyledText {
        visible: root.ready
        width: parent.width
        text: "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here."
        color: Theme.onSurfaceVariant
        font.pixelSize: Ui.fontSizeSmall
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    buttons: [
        DButton { visible: root.hasEdits; variant: "text"; text: "Revert edits"; onClicked: root.confirmRevert = true },
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { variant: "filled"; text: "Save"; enabled: root.valid && root.dirty; opacity: enabled ? 1 : 0.38; onClicked: root.save() }
    ]

    ConfirmDialog {
        id: revertDlg
        parent: Overlay.overlay
        heading: "Revert edits"
        message: "Are you sure you want to revert this metadata back to its original state?"
        confirmText: "Revert edits"
        onConfirmed: root.revert()
    }
    onConfirmRevertChanged: if (confirmRevert) { revertDlg.open(); confirmRevert = false; }
}
