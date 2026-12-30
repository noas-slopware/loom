import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's multi editor (dialog_edit_tracks / dialog_edit_albums, docs/ipc-protocol.md "The multi editor"): the tracks or albums
// ⋯ > "Edit..." names. 2 to 999 items open the three tabs (Metadata: every field shows its value or "Mixed"; Preferences: which
// layer wins per field; Options), 1000 or more only Preferences and Options (`mode: "many"`, Roon opens on Options).
// Only a field the user touched is sent: a field is "changed" once it is set, and a still-mixed field stays out of `fields`.
// loomd reads the editor back after a save, so the dialog stays open and shows what is stored now.
LoomDialog {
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
    heading: typeof info.title === "string" && info.title !== "" ? info.title : (isAlbum ? "Edit albums" : "Edit tracks")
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
        objEdits = { credits: { adds: [], removes: [] }, mainPerformers: { adds: [], removes: [] } };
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
        objEdits = { credits: { adds: [], removes: [] }, mainPerformers: { adds: [], removes: [] } };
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
        // The typed import date (EditRequiredVal<DateTime>): local "YYYY-MM-DDTHH:MM:SS".
        { key: "importDate", label: "Import date", type: "datetime" },
        { key: "pick", label: "Pick", type: "bool", dup: true }
    ]
    readonly property var albumFields: [
        { key: "type", label: "Album type", type: "choice", choices: ["Main", "Single", "ExtendedPlay", "Soundtrack", "Other"] },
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
        { key: "pick", label: "Pick", type: "bool", dup: true }
    ]
    readonly property var listFields: isAlbum ? [{ key: "genres", label: "Genres", hint: "Search for genre" }, { key: "labels", label: "Labels", hint: "Search for label" }] : []
    readonly property var prefFields: isAlbum
        ? [["title", "Title"], ["performedBy", "Album artist"], ["originalReleaseDate", "Original release date"], ["releaseDate", "Release date"],
           ["compilation", "Compilation"], ["labels", "Labels"], ["country", "Release country"], ["productCode", "Product code"], ["catalogNumber", "Catalog number"],
           ["mainImage", "Artwork"], ["performanceGrouping", "Multi-part composition grouping"]]
        : [["title", "Title"], ["mediaNumber", "Media number"], ["trackNumber", "Track number"], ["live", "Live"], ["performanceLocation", "Recording location"],
           ["performanceStartDate", "Recording start date"], ["performanceEndDate", "Recording end date"], ["importDate", "Import date"]]

    function touched(k) { return edits[k] !== undefined; }
    function setEdit(k, v) { const e = Object.assign({}, edits); e[k] = v; edits = e; }
    function unit(k) { return fields[k] || ({ mixed: true }); }
    function shown(k) { return touched(k) ? edits[k] : (unit(k).mixed ? undefined : unit(k).value); }
    function validDateTime(t) { return /^\s*\d{4}-\d{2}-\d{2}(T\d{2}:\d{2}(:\d{2})?)?\s*$/.test(String(t)); }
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
    readonly property var allFields: (isAlbum ? albumFields : trackFields).filter(f => !f.dup)
    readonly property bool datesValid: {
        for (const f of allFields) if (f.type === "date" && touched(f.key) && !validDate(edits[f.key])) return false;
        for (const f of allFields) if (f.type === "datetime" && touched(f.key) && !validDateTime(edits[f.key])) return false;
        return true;
    }
    function changedFields() {
        const out = {};
        for (const f of allFields) {
            if (!touched(f.key)) continue;
            const v = edits[f.key];
            out[f.key] = f.type === "int" ? parseInt(v, 10) : f.type === "bool" ? !!v : f.type === "datetime" ? String(v).trim().replace(/^(\d{4}-\d{2}-\d{2})$/, "$1T00:00:00").replace(/T(\d{2}:\d{2})$/, "T$1:00") : String(v).trim();
        }
        for (const l of listFields) {
            const e = listEdits[l.key];
            if (e.adds.length || e.removes.length) out[l.key] = { adds: e.adds, removes: e.removes };
        }
        for (const k of ["credits", "mainPerformers"]) {
            const e = objEdits[k];
            if (e.adds.length || e.removes.length)
                out[k] = { adds: e.adds.map(x => k === "credits" ? { performer: x.performer.id ? { id: x.performer.id } : { name: x.performer.name }, role: x.role } : (x.id ? { id: x.id } : { name: x.name })),
                           removes: e.removes.map(x => k === "credits" ? { performer: { id: x.performer.id }, role: x.role } : { id: x.id }) };
        }
        return out;
    }
    // Credits and primary artist links of the multi editor: adds and removes.
    property var objEdits: ({ credits: { adds: [], removes: [] }, mainPerformers: { adds: [], removes: [] } })
    function setObj(k, part, v) { const o = Object.assign({}, objEdits); o[k] = Object.assign({}, o[k]); o[k][part] = v; objEdits = o; }
    Lazy { id: multiAlbumizer; AlbumizerDialog {} }
    Lazy {
        id: multiPick
        ArtistPicker {
            property string forKey
            onPicked: p => { if (forKey === "credits") { rolePick.get().performer = p; rolePick.get().begin(); } else root.setObj("mainPerformers", "adds", root.objEdits.mainPerformers.adds.concat([p])); }
        }
    }
    Lazy { id: removePick; RemoveObjectsPicker { property string forKey; onDone: values => root.setObj(forKey, "removes", values) } }
    // popup_role_picker for a credit added here.
    Lazy {
        id: rolePick
        LoomDialog {
            id: rolePick
            property var performer
            readonly property var items: Roon.editPicker.kind === "roles" ? Roon.editPicker.items || [] : []
            heading: "Choose role"
            bodySpacing: 2
            function begin() { Roon.muse("editPicker", { kind: "roles", filter: "" }); open(); }
            DSearchField { width: parent.width; placeholderText: "Filter"; onTextEdited: Roon.muse("editPicker", { kind: "roles", filter: text.trim() }) }
            Repeater {
                model: rolePick.items
                delegate: ListRow { required property var modelData; width: rolePick.availableWidth; height: 44
                    onClicked: { rolePick.close(); root.setObj("credits", "adds", root.objEdits.credits.adds.concat([{ performer: rolePick.performer, role: modelData.name }])); }
                    LineText { anchors.verticalCenter: parent.verticalCenter; text: modelData.name } }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: rolePick.close() } ]
            onClosed: Roon.muse("editPickerClear")
        }
    }
    function changedPrefs() {
        const out = {};
        for (const k of Object.keys(prefDraft)) {
            if (["meta", "file", "display", "hide"].indexOf(prefDraft[k]) < 0) continue;
            // ImportDate takes "roon" (Prefer Roon import time) or "modification" (the file's modification time).
            out[k] = k === "importDate" ? (prefDraft[k] === "meta" ? "roon" : "modification") : prefDraft[k];
        }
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
    function tryClose() { if (dirty) leaveDlg.get().open(); else close(); }

    // ---- look --------------------------------------------------------------------------------------------------------
    LineText {
        width: parent.width
        visible: root.ready || root.many
        text: (root.info.header || ({})).title || ""
        color: Style.onSurfaceVariant
    }
    LoadingState { compact: true; visible: !root.ready && !root.failed; width: parent.width }
    EmptyState { compact: true; visible: root.failed; width: parent.width; icon: "error"; text: "Your Roon Server didn't send the editor." }
    // The tabs as the single editors draw them: chips that wrap (a phone cut the connected group off at its edge).
    Flow {
        width: parent.width
        visible: root.ready
        spacing: Style.spacingS
        Repeater {
            model: [{ text: root.isAlbum ? "Album options" : "Track options", value: "options" }, { text: "Metadata preference", value: "preferences" }].concat(root.many ? [] : [{ text: root.isAlbum ? "Edit albums" : "Edit tracks", value: "metadata" }])
            delegate: LoomChip { required property var modelData; text: modelData.text; selected: root.tab === modelData.value; onClicked: root.tab = modelData.value }
        }
    }

    // Metadata: one row per field, its value or "Mixed".
    Column {
        visible: root.ready && root.tab === "metadata" && !root.many
        width: parent.width
        spacing: Style.spacingM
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
                LineText { text: fld.modelData.label; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                ChoiceField {
                    visible: fld.modelData.type === "choice"
                    width: parent.width
                    options: (fld.modelData.choices || []).map(c => ({ value: c, label: c }))
                    value: fld.v === undefined || fld.v === null ? "" : String(fld.v)
                    placeholder: fld.mixedNow ? "Mixed" : "No value set"
                    onChoose: v => root.setEdit(fld.modelData.key, v)
                }
                LoomTextField {
                    visible: fld.modelData.type !== "bool" && fld.modelData.type !== "choice"
                    width: parent.width
                    text: fld.v === undefined || fld.v === null ? "" : String(fld.v)
                    placeholderText: fld.mixedNow ? "Mixed" : root.touched(fld.modelData.key) ? "(blank)" : "No value set"
                    isError: (fld.modelData.type === "date" && root.touched(fld.modelData.key) && !root.validDate(root.edits[fld.modelData.key]))
                           || (fld.modelData.type === "datetime" && root.touched(fld.modelData.key) && !root.validDateTime(root.edits[fld.modelData.key]))
                           || (fld.modelData.type === "int" && root.touched(fld.modelData.key) && !/^\s*\d+\s*$/.test(String(root.edits[fld.modelData.key])))
                    onEdited: root.setEdit(fld.modelData.key, text)
                }
                Row {
                    visible: fld.modelData.type === "bool"
                    spacing: Style.spacingM
                    ConnectedButtonGroup {
                        anchors.verticalCenter: parent.verticalCenter
                        buttonHeight: Style.buttonHeightXS
                        options: [{ text: "Yes", value: true }, { text: "No", value: false }]
                        value: fld.v
                        onSelected: val => root.setEdit(fld.modelData.key, val)
                    }
                    LineText { visible: fld.mixedNow; anchors.verticalCenter: parent.verticalCenter; text: "Mixed"; color: Style.onSurfaceVariant }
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
                spacing: Style.spacingXS
                LineText { text: lst.modelData.label; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    Repeater {
                        model: root.listValues(lst.modelData.key)
                        delegate: LoomChip {
                            required property string modelData
                            text: modelData
                            selected: true
                            removable: true
                            onClicked: root.listRemove(lst.modelData.key, modelData)
                            onRemoved: root.listRemove(lst.modelData.key, modelData)
                        }
                    }
                    LineText { visible: root.listValues(lst.modelData.key).length === 0; text: "No value set"; color: Style.onSurfaceVariant }
                }
                Row {
                    width: parent.width
                    spacing: Style.spacingS
                    LoomTextField {
                        width: parent.width - addBtn.width - Style.spacingS
                        placeholderText: lst.modelData.hint
                        text: root.listText[lst.modelData.key] || ""
                        onEdited: { const lt = Object.assign({}, root.listText); lt[lst.modelData.key] = text; root.listText = lt; }
                        onAccepted: root.listAdd(lst.modelData.key, text)
                    }
                    LoomButton { id: addBtn; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; text: "Add"; enabled: (root.listText[lst.modelData.key] || "").trim() !== ""; onClicked: root.listAdd(lst.modelData.key, root.listText[lst.modelData.key]) }
                }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    Repeater {
                        model: root.listSuggestions(lst.modelData.key)
                        delegate: LoomChip { required property string modelData; text: modelData; onClicked: root.listAdd(lst.modelData.key, modelData) }
                    }
                }
            }
        }
        // Credits and (albums) primary artist links: what is added goes to every item, "Remove ..." takes it off every item.
        Repeater {
            model: root.ready ? ["credits"].concat(root.isAlbum ? ["mainPerformers"] : []).filter(k => !!root.fields[k]) : []
            delegate: Column {
                id: obj
                required property string modelData
                readonly property bool cred: modelData === "credits"
                readonly property var ed: root.objEdits[modelData]
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: obj.cred ? "Credits" : "Primary artist links"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                LineText { text: (root.fields[obj.modelData].values || []).length + (obj.cred ? " credits" : " primary artist links"); color: Style.onSurfaceVariant }
                Flow {
                    width: parent.width
                    spacing: Style.spacingXS
                    Repeater {
                        model: obj.ed.adds
                        delegate: LoomChip { required property var modelData; required property int index; text: obj.cred ? modelData.performer.name + " (" + modelData.role + ")" : modelData.name; selected: true; removable: true
                            onRemoved: root.setObj(obj.modelData, "adds", obj.ed.adds.filter((x, i) => i !== index)) }
                    }
                    Repeater {
                        model: obj.ed.removes
                        delegate: LoomChip { required property var modelData; required property int index; text: (obj.cred ? modelData.performer.name + " (" + modelData.role + ")" : modelData.name) + " removed"; removable: true
                            onRemoved: root.setObj(obj.modelData, "removes", obj.ed.removes.filter((x, i) => i !== index)) }
                    }
                }
                Row {
                    spacing: Style.spacingS
                    LoomButton { variant: "tonal"; iconName: "add"; text: "Add"; buttonHeight: Style.buttonHeightXS; onClicked: { multiPick.get().forKey = obj.modelData; multiPick.get().begin(); } }
                    LoomButton { variant: "text"; iconName: "remove"; text: obj.cred ? "Remove credits" : "Remove primary artist links"; buttonHeight: Style.buttonHeightXS
                        onClicked: { removePick.get().forKey = obj.modelData; removePick.get().begin(obj.cred ? "Remove credits" : "Remove primary artist links",
                            (root.fields[obj.modelData].values || []).map((v, i) => ({ key: String(i), image: obj.cred ? v.performer.image : v.image, title: obj.cred ? v.performer.name : v.name, subtitle: obj.cred ? v.role : "", value: v })), []); }
                    }
                }
            }
        }
        // Tracks: the import date from the files (Roon's "Set from file creation date" / "Set from file modification date").
        Column {
            visible: !root.isAlbum && !!root.info.importDate
            width: parent.width
            spacing: Style.spacingXS
            LineText { text: "Import date"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            Flow {
                width: parent.width
                spacing: Style.spacingS
                LoomChip {
                    text: "Set from file creation date"
                    selected: root.importDraft === "creation"
                    enabled: !!(root.info.importDate || {}).fromCreation
                    opacity: enabled ? 1 : 0.38
                    onClicked: root.importDraft = root.importDraft === "creation" ? "" : "creation"
                }
                LoomChip {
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
        spacing: Style.spacingM
        LineText {
            width: parent.width
            text: "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here."
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        LineText { text: "Set preference for " + (root.info.count || root.editOids.length) + " " + root.noun + ":"; font.weight: Style.fontWeightMedium }
        // Roon's two links per field ("Prefer Roon" / "Prefer file") and the checkmark that clears the choice.
        Repeater {
            model: root.ready ? root.prefFields : []
            delegate: Item {
                id: pref
                required property var modelData
                readonly property string cur: root.prefDraft[modelData[0]] || ""
                function pick(v) { const d = Object.assign({}, root.prefDraft); if (v === "") delete d[pref.modelData[0]]; else d[pref.modelData[0]] = v; root.prefDraft = d; }
                width: parent.width
                height: 40
                LineText { anchors.left: parent.left; anchors.right: prefBtns.left; anchors.verticalCenter: parent.verticalCenter; text: pref.modelData[1] }
                Row {
                    id: prefBtns
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingXS
                    LoomButton { variant: pref.cur === "meta" ? "tonal" : "text"; text: "Prefer Roon"; buttonHeight: Style.buttonHeightXS; onClicked: pref.pick("meta") }
                    LoomButton { variant: pref.cur === "file" ? "tonal" : "text"; text: "Prefer file"; buttonHeight: Style.buttonHeightXS; onClicked: pref.pick("file") }
                    LoomIconButton { visible: pref.cur !== ""; iconName: "check"; tooltipText: "Clear"; buttonSize: 32; onClicked: pref.pick("") }
                }
            }
        }
        // Whether the albums' discs show their own title, cover and date.
        Column {
            id: discPref
            visible: root.isAlbum && Roon.coreFeatures.displayDiscMetadata === true
            width: parent.width
            spacing: Style.spacingXS
            readonly property string cur: root.prefDraft.displayDiscMetadata || ""
            function pick(v) { const d = Object.assign({}, root.prefDraft); if (v === "" || v === cur) delete d.displayDiscMetadata; else d.displayDiscMetadata = v; root.prefDraft = d; }
            LineText { width: parent.width; topPadding: Style.spacingS; text: "Set preference for the discs of " + (root.info.count || root.editOids.length) + " " + root.noun + ":"; font.weight: Style.fontWeightMedium }
            Item {
                width: parent.width; height: 40
                LineText { anchors.left: parent.left; anchors.right: discBtns.left; anchors.verticalCenter: parent.verticalCenter; text: "Disc metadata" }
                Row {
                    id: discBtns
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingXS
                    LoomButton { variant: discPref.cur === "display" ? "tonal" : "text"; text: "Display"; buttonHeight: Style.buttonHeightXS; onClicked: discPref.pick("display") }
                    LoomButton { variant: discPref.cur === "hide" ? "tonal" : "text"; text: "Hide"; buttonHeight: Style.buttonHeightXS; onClicked: discPref.pick("hide") }
                    LoomIconButton { visible: discPref.cur !== ""; iconName: "check"; tooltipText: "Clear"; buttonSize: 32; onClicked: discPref.pick("") }
                }
            }
        }
    }

    // Options: Roon's Track options / Album options (hide, "Your file", delete), each acting at once on every item.
    Column {
        id: optionsTab
        visible: root.ready && root.tab === "options"
        width: parent.width
        spacing: Style.spacingS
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
        // Roon's grouping options: "Merge albums" / "Group alternate versions" (albums), "Group tracks" (tracks).
        Column {
            width: parent.width
            spacing: 2
            LineText { text: root.isAlbum ? "Merge albums" : "Group tracks"; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; text: root.isAlbum ? "Merges the selected albums into one new album." : "Opens the track grouping editor, where you can confirm the track list and create a new album."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "call_merge"; text: root.isAlbum ? "Merge albums" : "Group tracks"
                onClicked: { const o = root.editOids, a = root.isAlbum; root.close(); multiAlbumizer.get().begin(a ? { albums: o } : { tracks: o }); } }
        }
        Column {
            visible: root.isAlbum
            width: parent.width
            spacing: 2
            LineText { text: "Group alternate versions"; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
            LineText { width: parent.width; text: "Groups multiple versions of the same album so they appear as a single cover in Loom. You can still access every version of the album by clicking “Other versions of this album”."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "library_books"; text: "Group alternate versions"; onClicked: { Roon.muse("versionsGroup", { oids: root.editOids }); root.close(); } }
        }
        // Roon's "Visibility in Loom": Hide and Unhide, each with its text; they act at once and close the editor.
        Column {
            width: parent.width
            spacing: 2
            LineText { text: "Visibility in Loom"; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
            LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "visibility_off"; text: "Hide " + root.noun; onClicked: { Roon.muse("libHide", { kind: root.kind, oids: root.editOids, hide: true }); root.close(); } }
            LineText { width: parent.width; text: root.isAlbum ? "Sets these albums as hidden. By default, hidden albums are not shown in Loom, although this can be changed from Settings." : "Sets these tracks as hidden. Hidden tracks are not shown in Loom by default, although this can be changed from Settings."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "visibility"; text: "Unhide " + root.noun; onClicked: { Roon.muse("libHide", { kind: root.kind, oids: root.editOids, hide: false }); root.close(); } }
            LineText { width: parent.width; text: root.isAlbum ? "Unhides albums you’ve previously hidden in Loom. To see all hidden albums, visit Settings." : "Unhides tracks you’ve previously hidden in Loom. To see all hidden tracks, visit Settings."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        LineText { text: "Your file"; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant; topPadding: Style.spacingS }
        Repeater {
            id: opsRep
            model: optionsTab.ops
            delegate: Column {
                id: opItem
                required property var modelData
                width: optionsTab.width
                spacing: 2
                LoomButton {
                    variant: "tonal"; buttonHeight: Style.buttonHeightS
                    iconName: opItem.modelData.icon
                    text: root.isAlbum ? opItem.modelData.album : opItem.modelData.track
                    onClicked: Roon.muse(opItem.modelData.op, { kind: root.kind, oids: root.editOids })
                }
                LineText {
                    width: parent.width
                    text: root.isAlbum ? opItem.modelData.albumText : opItem.modelData.text
                    color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall
                    wrapMode: Text.WordWrap; elide: Text.ElideNone
                }
            }
        }
        // Roon's delete (the editors' Options > "Delete tracks" / "Delete albums"): the delete flow's own dialogs take it from here.
        Column {
            width: parent.width
            spacing: 2
            LoomButton {
                id: deleteBtn
                variant: "text"; buttonHeight: Style.buttonHeightS
                iconName: "delete_forever"
                text: "Delete " + root.noun
                onClicked: { const k = root.kind, o = root.editOids; root.close(); Roon.muse("previewDelete", { kind: k, oids: o }); }
            }
            LineText {
                width: parent.width
                text: "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Loom library."
                color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall
                wrapMode: Text.WordWrap; elide: Text.ElideNone
            }
        }
    }
    // Screenshot hook: every Options button once, and Save with what the mock has (the log shows the calls).
    function shotFire() {
        tab = "options";
        for (let i = 0; i < opsRep.count; i++) opsRep.itemAt(i).children[0].clicked();
    }

    buttons: [
        LoomButton { variant: "text"; text: root.dirty ? "Cancel" : "Close"; onClicked: root.tryClose() },
        LoomButton { variant: "filled"; text: "Save"; visible: root.tab !== "options" || root.dirty; enabled: root.dirty && root.datesValid && root.intsValid; opacity: enabled ? 1 : 0.38; onClicked: root.save() }
    ]
    Lazy {
        id: leaveDlg
        ConfirmDialog {
            parent: Overlay.overlay
            heading: root.heading
            message: "Are you sure you want to leave without saving your changes?"
            confirmText: "Leave"
            onConfirmed: root.close()
        }
    }
}
