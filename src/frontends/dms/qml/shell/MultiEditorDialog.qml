import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's multi editor (dialog_edit_tracks / dialog_edit_albums, docs/ipc-protocol.md "The multi editor"): the tracks or albums
// ⋯ > "Edit..." names. 2 to 999 items open the three tabs (Metadata: every field shows its value or "Mixed"; Preferences: which
// layer wins per field; Options), 1000 or more only Preferences and Options (`mode: "many"`, Roon opens on Options).
// Only a field the user touched is sent: a field is "changed" once it is set, and a still-mixed field stays out of `fields`.
// loomd reads the editor back after a save, so the dialog stays open and shows what is stored now.
DDialog {
    id: root
    readonly property var info: Roon.editInfo || ({})
    readonly property bool multi: !!info.multi
    readonly property bool ready: multi && info.loading === false && !info.failed
    readonly property bool failed: multi && !!info.failed
    readonly property bool many: info.mode === "many"
    property string kind: "track"
    property var oids: []
    readonly property bool isAlbum: kind === "album"
    readonly property string noun: isAlbum ? "albums" : "tracks"
    readonly property var fields: info.fields || ({})
    heading: info.title || (isAlbum ? "Edit albums" : "Edit tracks")
    dialogWidth: 580
    // "metadata", "preferences" or "options".
    property string tab: "metadata"

    // key -> the value the user set (a field that is not here is untouched).
    property var edits: ({})
    property var prefDraft: ({})
    property string importDraft: ""
    // genres / labels: {adds, removes}
    property var listEdits: ({ genres: { adds: [], removes: [] }, labels: { adds: [], removes: [] } })
    property var listText: ({ genres: "", labels: "" })

    function openFor(k, o) {
        kind = k;
        oids = (o || []).map(x => String(x));
        edits = ({}); prefDraft = ({}); importDraft = "";
        listEdits = { genres: { adds: [], removes: [] }, labels: { adds: [], removes: [] } };
        listText = { genres: "", labels: "" };
        tab = "metadata";
        Roon.muse("editLoad", { kind: k, oids: oids });
        open();
    }
    // The prop's own oids are what the calls use (loomd resolved a Select all there).
    readonly property var editOids: info.oids && info.oids.length ? info.oids : oids
    onClosed: { Roon.muse("editClear", {}); confirmLeave = false; }
    onReadyChanged: if (ready) {
        edits = ({}); prefDraft = ({}); importDraft = "";
        listEdits = { genres: { adds: [], removes: [] }, labels: { adds: [], removes: [] } };
        tab = many ? (info.page === "Options" ? "options" : "preferences") : (tab === "options" ? "options" : "metadata");
    }
    onManyChanged: if (many && tab === "metadata") tab = "preferences"

    // ---- fields ------------------------------------------------------------------------------------------------------
    readonly property var trackFields: [
        { key: "mediaNumber", label: "Media number", type: "int" },
        { key: "performanceLocation", label: "Recording location", type: "text" },
        { key: "performanceStartDate", label: "Recording start date", type: "date" },
        { key: "performanceEndDate", label: "Recording end date", type: "date" },
        { key: "live", label: "Live", type: "bool" },
        { key: "pick", label: "Pick", type: "bool" },
        { key: "explicit", label: "Contains explicit lyrics", type: "bool" },
        { key: "hidden", label: "Hidden track", type: "bool" }
    ]
    readonly property var albumFields: [
        { key: "version", label: "Version", type: "text" },
        { key: "performedBy", label: "Performed by", type: "text" },
        { key: "country", label: "Release country", type: "text" },
        { key: "originalReleaseDate", label: "Original release date", type: "date" },
        { key: "releaseDate", label: "Release date", type: "date" },
        { key: "recordingStartDate", label: "Recording start date", type: "date" },
        { key: "recordingEndDate", label: "Recording end date", type: "date" },
        { key: "compilation", label: "Compilation", type: "bool" },
        { key: "live", label: "Live", type: "bool" },
        { key: "bootleg", label: "Bootleg", type: "bool" },
        { key: "pick", label: "Pick", type: "bool" },
        { key: "explicit", label: "Contains explicit lyrics", type: "bool" },
        { key: "hidden", label: "Hidden album", type: "bool" }
    ]
    readonly property var listFields: isAlbum ? [{ key: "genres", label: "Genres", hint: "Search for genre" }, { key: "labels", label: "Labels", hint: "Search for label" }] : []
    readonly property var prefFields: isAlbum
        ? [["title", "Title"], ["performedBy", "Performed by"], ["originalReleaseDate", "Original release date"], ["releaseDate", "Release date"],
           ["compilation", "Compilation"], ["labels", "Labels"], ["country", "Release country"], ["productCode", "Product code"], ["catalogNumber", "Catalog number"]]
        : [["title", "Title"], ["mediaNumber", "Media number"], ["trackNumber", "Track number"], ["live", "Live"], ["performanceLocation", "Recording location"],
           ["performanceStartDate", "Recording start date"], ["performanceEndDate", "Recording end date"]]

    function touched(k) { return edits[k] !== undefined; }
    function setEdit(k, v) { const e = Object.assign({}, edits); e[k] = v; edits = e; }
    function unit(k) { return fields[k] || ({ mixed: true }); }
    function shown(k) { return touched(k) ? edits[k] : (unit(k).mixed ? undefined : unit(k).value); }
    function validDate(t) { return String(t).trim() === "" || /^\s*\d{4}(-\d{1,2}(-\d{1,2})?)?\s*$/.test(t); }
    function listValues(k) {
        const base = ((unit(k).values) || []).filter(v => listEdits[k].removes.indexOf(v) < 0);
        for (const a of listEdits[k].adds) if (base.indexOf(a) < 0) base.push(a);
        return base;
    }
    function listAdd(k, text) {
        const t = String(text).trim();
        if (t === "") return;
        const e = Object.assign({}, listEdits), x = { adds: e[k].adds.slice(), removes: e[k].removes.filter(r => r !== t) };
        if (x.adds.indexOf(t) < 0 && ((unit(k).values || []).indexOf(t) < 0 || e[k].removes.indexOf(t) >= 0)) x.adds.push(t);
        e[k] = x; listEdits = e;
        const lt = Object.assign({}, listText); lt[k] = ""; listText = lt;
    }
    function listRemove(k, v) {
        const e = Object.assign({}, listEdits), x = { adds: e[k].adds.filter(a => a !== v), removes: e[k].removes.slice() };
        if ((unit(k).values || []).indexOf(v) >= 0 && x.removes.indexOf(v) < 0) x.removes.push(v);
        e[k] = x; listEdits = e;
    }
    function listSuggestions(k) {
        const q = String(listText[k] || "").trim().toLowerCase();
        if (q === "" || k !== "genres") return [];
        const rows = Roon.list("genres"), out = [], have = listValues(k);
        if (!rows) return out;
        for (let i = 0; i < rows.count && out.length < 6; i++) {
            const t = rows.get(i).title || "";
            if (t.toLowerCase().indexOf(q) >= 0 && have.indexOf(t) < 0) out.push(t);
        }
        return out;
    }
    readonly property var allFields: isAlbum ? albumFields : trackFields
    readonly property bool datesValid: {
        for (const f of allFields) if (f.type === "date" && touched(f.key) && !validDate(edits[f.key])) return false;
        return true;
    }
    function changedFields() {
        const out = {};
        for (const f of allFields) {
            if (!touched(f.key)) continue;
            const v = edits[f.key];
            out[f.key] = f.type === "int" ? parseInt(v, 10) : f.type === "bool" ? !!v : String(v).trim();
        }
        for (const l of listFields) {
            const e = listEdits[l.key];
            if (e.adds.length || e.removes.length) out[l.key] = { adds: e.adds, removes: e.removes };
        }
        return out;
    }
    function changedPrefs() {
        const out = {};
        for (const k of Object.keys(prefDraft)) if (prefDraft[k] === "meta" || prefDraft[k] === "file") out[k] = prefDraft[k];
        return out;
    }
    readonly property bool dirty: ready && (Object.keys(changedFields()).length > 0 || Object.keys(changedPrefs()).length > 0 || importDraft !== "")
    readonly property bool intsValid: {
        for (const f of allFields) if (f.type === "int" && touched(f.key) && !/^\s*\d+\s*$/.test(String(edits[f.key]))) return false;
        return true;
    }
    function save() {
        if (!dirty || !datesValid || !intsValid) return;
        const a = { kind: kind, oids: editOids, fields: changedFields() };
        const p = changedPrefs();
        if (Object.keys(p).length) a.prefs = p;
        if (importDraft !== "") a.importDate = importDraft;
        Roon.muse("editSave", a);
    }
    // The prompt Roon shows when a dialog with edits is dismissed.
    property bool confirmLeave: false
    function tryClose() { if (dirty) leaveDlg.open(); else close(); }

    // ---- look --------------------------------------------------------------------------------------------------------
    StyledText {
        width: parent.width
        visible: root.ready || root.many
        text: (root.info.header || ({})).title || ""
        color: Theme.onSurfaceVariant
    }
    StyledText { visible: !root.ready && !root.failed; text: "Loading…"; color: Theme.onSurfaceVariant }
    StyledText { visible: root.failed; width: parent.width; text: "Roon didn't send the editor."; color: Theme.error }
    ConnectedButtonGroup {
        visible: root.ready
        options: (root.many ? [] : [{ text: "Metadata", value: "metadata" }]).concat([{ text: "Preferences", value: "preferences" }, { text: root.isAlbum ? "Album options" : "Track options", value: "options" }])
        value: root.tab
        labelMode: "all"
        onSelected: v => root.tab = v
    }

    // Metadata: one row per field, its value or "Mixed".
    Column {
        visible: root.ready && root.tab === "metadata" && !root.many
        width: parent.width
        spacing: Ui.spacingM
        Repeater {
            model: root.ready ? root.allFields : []
            delegate: Column {
                id: fld
                required property var modelData
                readonly property var u: root.unit(modelData.key)
                readonly property var v: root.shown(modelData.key)
                readonly property bool mixedNow: !root.touched(modelData.key) && !!u.mixed
                width: parent.width
                spacing: 2
                StyledText { text: fld.modelData.label; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                DTextField {
                    visible: fld.modelData.type !== "bool"
                    width: parent.width
                    text: fld.v === undefined || fld.v === null ? "" : String(fld.v)
                    placeholder: fld.mixedNow ? "Mixed" : root.touched(fld.modelData.key) ? "(blank)" : "No value set"
                    error: (fld.modelData.type === "date" && root.touched(fld.modelData.key) && !root.validDate(root.edits[fld.modelData.key]))
                           || (fld.modelData.type === "int" && root.touched(fld.modelData.key) && !/^\s*\d+\s*$/.test(String(root.edits[fld.modelData.key])))
                    onEdited: root.setEdit(fld.modelData.key, inputItem.text)
                }
                Row {
                    visible: fld.modelData.type === "bool"
                    spacing: Ui.spacingM
                    ConnectedButtonGroup {
                        anchors.verticalCenter: parent.verticalCenter
                        buttonHeight: Ui.buttonHeightXS
                        options: [{ text: "Yes", value: true }, { text: "No", value: false }]
                        value: fld.v
                        onSelected: val => root.setEdit(fld.modelData.key, val)
                    }
                    StyledText { visible: fld.mixedNow; anchors.verticalCenter: parent.verticalCenter; text: "Mixed"; color: Theme.onSurfaceVariant }
                }
            }
        }
        // Genres and labels: chips for what the albums have (together); an add or a remove touches every album.
        Repeater {
            model: root.ready ? root.listFields : []
            delegate: Column {
                id: lst
                required property var modelData
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: lst.modelData.label; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    Repeater {
                        model: root.listValues(lst.modelData.key)
                        delegate: DChip {
                            required property string modelData
                            text: modelData
                            selected: true
                            removable: true
                            onClicked: root.listRemove(lst.modelData.key, modelData)
                            onRemoved: root.listRemove(lst.modelData.key, modelData)
                        }
                    }
                    StyledText { visible: root.listValues(lst.modelData.key).length === 0; text: "No value set"; color: Theme.onSurfaceVariant }
                }
                Row {
                    width: parent.width
                    spacing: Ui.spacingS
                    DTextField {
                        width: parent.width - addBtn.width - Ui.spacingS
                        placeholder: lst.modelData.hint
                        text: root.listText[lst.modelData.key] || ""
                        onEdited: { const lt = Object.assign({}, root.listText); lt[lst.modelData.key] = inputItem.text; root.listText = lt; }
                        onAccepted: root.listAdd(lst.modelData.key, text)
                    }
                    DButton { id: addBtn; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; text: "Add"; enabled: (root.listText[lst.modelData.key] || "").trim() !== ""; onClicked: root.listAdd(lst.modelData.key, root.listText[lst.modelData.key]) }
                }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    Repeater {
                        model: root.listSuggestions(lst.modelData.key)
                        delegate: DChip { required property string modelData; text: modelData; onClicked: root.listAdd(lst.modelData.key, modelData) }
                    }
                }
            }
        }
        // Tracks: the import date from the files (Roon's "Set from file creation date" / "Set from file modification date").
        Column {
            visible: !root.isAlbum && !!root.info.importDate
            width: parent.width
            spacing: Ui.spacingXS
            StyledText { text: "Import date"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                DChip {
                    text: "Set from file creation date"
                    selected: root.importDraft === "creation"
                    enabled: !!(root.info.importDate || {}).fromCreation
                    opacity: enabled ? 1 : 0.38
                    onClicked: root.importDraft = root.importDraft === "creation" ? "" : "creation"
                }
                DChip {
                    text: "Set from file modification date"
                    selected: root.importDraft === "modification"
                    enabled: !!(root.info.importDate || {}).fromModification
                    opacity: enabled ? 1 : 0.38
                    onClicked: root.importDraft = root.importDraft === "modification" ? "" : "modification"
                }
            }
        }
    }

    // Preferences: Roon's "Metadata preference" (which layer wins), per field, for every item at once.
    Column {
        visible: root.ready && root.tab === "preferences"
        width: parent.width
        spacing: Ui.spacingM
        StyledText {
            width: parent.width
            text: "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here."
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Repeater {
            model: root.ready ? root.prefFields : []
            delegate: Row {
                id: pref
                required property var modelData
                width: parent.width
                StyledText { width: parent.width - prefChoice.width; anchors.verticalCenter: parent.verticalCenter; text: "Set preference for " + pref.modelData[1] }
                ChoiceField {
                    id: prefChoice
                    fieldWidth: 170
                    value: root.prefDraft[pref.modelData[0]] || ""
                    options: [{ value: "", label: "Unchanged" }, { value: "meta", label: "Roon" }, { value: "file", label: "Your files" }]
                    onChoose: v => { const d = Object.assign({}, root.prefDraft); if (v === "") delete d[pref.modelData[0]]; else d[pref.modelData[0]] = v; root.prefDraft = d; }
                }
            }
        }
    }

    // Options: Roon's Track options / Album options (hide, "Your file", delete), each acting at once on every item.
    Column {
        id: optionsTab
        visible: root.ready && root.tab === "options"
        width: parent.width
        spacing: Ui.spacingS
        readonly property var ops: [
            { op: "libReScan", icon: "refresh", track: "Rescan tracks", album: "Rescan albums",
              text: "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder.",
              albumText: "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album." },
            { op: "libReIdentify", icon: "manage_search", track: "Re-identify tracks", album: "Re-identify albums",
              text: "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously.",
              albumText: "Tries to match these albums to Roon's database, just like a new import. This will not affect any edits you've made previously." },
            { op: "libReAnalyze", icon: "graphic_eq", track: "Re-analyze tracks", album: "Re-analyze albums",
              text: "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis.",
              albumText: "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis." }
        ]
        // Hide / Unhide for the selection that has no field list to set it in (1000 or more).
        Column {
            visible: root.many
            width: parent.width
            spacing: 2
            StyledText { text: "Visibility in Roon"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
            Row {
                spacing: Ui.spacingS
                DButton { variant: "tonal"; buttonHeight: Ui.buttonHeightS; iconName: "visibility_off"; text: "Hide " + root.noun; onClicked: Roon.muse("libHide", { kind: root.kind, oids: root.editOids, hide: true }) }
                DButton { variant: "tonal"; buttonHeight: Ui.buttonHeightS; iconName: "visibility"; text: "Unhide " + root.noun; onClicked: Roon.muse("libHide", { kind: root.kind, oids: root.editOids, hide: false }) }
            }
        }
        StyledText { text: "Your file"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
        Repeater {
            id: opsRep
            model: optionsTab.ops
            delegate: Column {
                id: opItem
                required property var modelData
                width: optionsTab.width
                spacing: 2
                DButton {
                    variant: "tonal"; buttonHeight: Ui.buttonHeightS
                    iconName: opItem.modelData.icon
                    text: root.isAlbum ? opItem.modelData.album : opItem.modelData.track
                    onClicked: Roon.muse(opItem.modelData.op, { kind: root.kind, oids: root.editOids })
                }
                StyledText {
                    width: parent.width
                    text: root.isAlbum ? opItem.modelData.albumText : opItem.modelData.text
                    color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall
                    wrapMode: Text.WordWrap; elide: Text.ElideNone
                }
            }
        }
        // Roon's delete (the editors' Options > "Delete tracks" / "Delete albums"): the delete flow's own dialogs take it from here.
        DButton {
            id: deleteBtn
            variant: "text"; buttonHeight: Ui.buttonHeightS
            iconName: "delete_forever"
            text: "Delete " + root.noun
            onClicked: { const k = root.kind, o = root.editOids; root.close(); Roon.muse("previewDelete", { kind: k, oids: o }); }
        }
        StyledText {
            width: parent.width
            text: "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Roon library."
            color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap; elide: Text.ElideNone
        }
    }
    // Screenshot hook: every Options button once, and Save with what the mock has (the log shows the calls).
    function shotFire() {
        tab = "options";
        for (let i = 0; i < opsRep.count; i++) opsRep.itemAt(i).children[0].clicked();
    }

    buttons: [
        DButton { variant: "text"; text: root.dirty ? "Cancel" : "Close"; onClicked: root.tryClose() },
        DButton { variant: "filled"; text: "Save"; visible: root.tab !== "options" || root.dirty; enabled: root.dirty && root.datesValid && root.intsValid; opacity: enabled ? 1 : 0.38; onClicked: root.save() }
    ]
    ConfirmDialog {
        id: leaveDlg
        parent: Overlay.overlay
        heading: root.heading
        message: "Are you sure you want to leave without saving your changes?"
        confirmText: "Leave"
        onConfirmed: root.close()
    }
}
