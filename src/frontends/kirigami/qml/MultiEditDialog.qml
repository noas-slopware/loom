import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "editors/EditUtil.js" as U

// Roon's editor for several tracks or albums (dialog_edit_tracks / dialog_edit_albums, ⋯ > "Edit..." on a selection). Tabs: "Edit tracks" /
// "Edit albums", "Metadata preference", "Track options" / "Album options". Every field shows its common value or "Mixed"; saving writes
// only what was changed (a mixed field you didn't touch is left alone); genres, labels, credits and primary artist links are adds and
// removes. "Metadata preference" sets Prefer Roon / Prefer file for every item (editSave prefs). With 1000 or more items (`mode: "many"`)
// Roon opens straight on the options tab, with only the preferences left. Leaving with unsaved changes asks "Confirm".
SheetDialog {
    id: root
    readonly property var info: Roon.editInfo || ({})
    readonly property bool multi: !!info.multi
    readonly property bool isAlbum: info.kind === "album"
    readonly property bool isWork: info.kind === "work"
    readonly property bool many: info.mode === "many"
    readonly property bool ready: multi && !info.loading && !info.failed && (many || !!info.fields)
    readonly property var fields: info.fields || ({})
    readonly property var oids: info.oids || []
    readonly property int count: info.count || oids.length
    property bool asked: false
    property var edits: ({})              // key -> the value the user set (text, number, bool, or {adds, removes})
    property var prefs: ({})              // key -> "meta" | "file" | ... (the Metadata preference tab)
    property string importDate: ""        // "creation" | "modification": the tracks' import date from the files
    property var tab: "edit"              // "edit" | "prefs" | "options" (the numbers 0 and 1 are the old two tabs: edit and options)
    readonly property string tabId: tab === 1 || tab === "options" || (many && tab !== "prefs") ? "options" : tab === "prefs" ? "prefs" : "edit"
    property bool leaveAsked: false
    property var leaveThen: null
    property bool saving: false
    property string pickMode: "credit"
    property string pickKey: ""
    property var pendingPerformer: null
    readonly property bool dirty: Object.keys(edits).length > 0 || Object.keys(prefs).length > 0 || importDate !== ""
    readonly property string noun: isAlbum ? "albums" : isWork ? "compositions" : "tracks"

    readonly property var trackDefs: [
        { id: "mediaNumber", label: "Media number", type: "int" }, { id: "live", label: "Live", type: "bool" }, { id: "pick", label: "Pick", type: "bool" },
        { id: "performanceLocation", label: "Recording location", type: "text" },
        { id: "performanceStartDate", label: "Recording start date", type: "date" }, { id: "performanceEndDate", label: "Recording end date", type: "date" },
        { id: "importDate", label: "Import date", type: "datetime" },
        { id: "credits", label: "Credits", type: "credits" }]
    readonly property var albumDefs: [
        { id: "performedBy", label: "Album artist", type: "text" }, { id: "version", label: "Version", type: "text" },
        { id: "type", label: "Album type", type: "choice", choices: ["Main", "Single", "ExtendedPlay", "Soundtrack", "Other"] },
        { id: "country", label: "Release country", type: "country" },
        { id: "originalReleaseDate", label: "Original release date", type: "date" }, { id: "releaseDate", label: "Release date", type: "date" },
        { id: "recordingStartDate", label: "Recording start date", type: "date" }, { id: "recordingEndDate", label: "Recording end date", type: "date" },
        { id: "explicit", label: "Contains explicit lyrics", type: "bool" }, { id: "bootleg", label: "Bootleg", type: "bool" },
        { id: "compilation", label: "Compilation", type: "bool" }, { id: "live", label: "Live", type: "bool" }, { id: "pick", label: "Pick", type: "bool" },
        { id: "genres", label: "Genres", type: "strings" }, { id: "labels", label: "Labels", type: "strings" },
        { id: "credits", label: "Credits", type: "credits" }, { id: "mainPerformers", label: "Primary artist links", type: "performers" }]
    // Several compositions (MultiWorkEdit): type, period, form, the composition dates and the composers as adds and removes.
    readonly property var workDefs: [
        { id: "type", label: "Type", type: "text" }, { id: "period", label: "Period", type: "text" }, { id: "form", label: "Form", type: "text" },
        { id: "compositionStartDate", label: "Composition start date", type: "date" }, { id: "compositionEndDate", label: "Composition end date", type: "date" },
        { id: "composers", label: "Composers", type: "performers" }]
    // Only the fields the Core sent.
    readonly property var defs: (isAlbum ? albumDefs : isWork ? workDefs : trackDefs).filter(d => fields[d.id] !== undefined)
    readonly property var tabs: [
        { id: "edit", label: isAlbum ? "Edit albums" : isWork ? "Edit compositions" : "Edit tracks", visible: !many },
        { id: "prefs", label: "Metadata preference", visible: !isWork },
        { id: "options", label: isAlbum ? "Album options" : isWork ? "Composition options" : "Track options" }
    ]

    function openFor(kind, selection) {
        asked = true;
        edits = ({});
        prefs = ({});
        importDate = "";
        tab = "edit";
        leaveAsked = false;
        saving = false;
        Roon.muse("editLoad", Object.assign({ kind: kind }, selection));
        open();
    }
    function unit(k) { return fields[k] || ({}); }
    function listKind(k) { return k === "credits" ? "credits" : (k === "mainPerformers" || k === "composers") ? "performers" : "strings"; }
    function setEdit(k, v) {
        const e = Object.assign({}, edits);
        e[k] = v;
        edits = e;
    }
    function dropEdit(k) {
        const e = Object.assign({}, edits);
        delete e[k];
        edits = e;
    }
    // ---- lists: what is added and what is taken away; what the items have is for reference
    function listEdit(k) { return edits[k] || { adds: [], removes: [] }; }
    function listShown(k) {
        const le = listEdit(k), kd = listKind(k);
        return (unit(k).values || []).filter(v => U.indexOfElement(kd, le.removes, v) < 0).concat(le.adds);
    }
    function setLists(k, adds, removes) {
        if (adds.length === 0 && removes.length === 0) dropEdit(k);
        else setEdit(k, { adds: adds, removes: removes });
    }
    function listAdd(k, el) {
        const kd = listKind(k), le = listEdit(k), key = U.elementKey(kd, el);
        const removes = le.removes.filter(x => U.elementKey(kd, x) !== key);
        const had = U.indexOfElement(kd, unit(k).values || [], el) >= 0;
        const adds = had || U.indexOfElement(kd, le.adds, el) >= 0 ? le.adds : le.adds.concat([el]);
        const t = kd === "strings" ? String(el).trim() : null;
        if (t === "")
            return;
        setLists(k, adds, removes);
    }
    function listRemove(k, el) {
        const kd = listKind(k), le = listEdit(k), key = U.elementKey(kd, el);
        if (U.indexOfElement(kd, le.adds, el) >= 0)
            setLists(k, le.adds.filter(x => U.elementKey(kd, x) !== key), le.removes);
        else if (U.indexOfElement(kd, le.removes, el) < 0)
            setLists(k, le.adds, le.removes.concat([el]));
    }
    function setRemoves(k, els) {
        const kd = listKind(k), le = listEdit(k);
        setLists(k, le.adds.filter(x => U.indexOfElement(kd, els, x) < 0), els);
    }
    function pickedPerformer(p) {
        if (pickMode === "performers") {
            listAdd(pickKey, p);
            return;
        }
        pendingPerformer = p;
        rolePicker.openFor();
    }
    function removeObjects(k) {
        const kd = listKind(k), values = U.unique(kd, unit(k).values || []);
        const items = values.map(v => kd === "credits" ? { title: v.performer.name, subtitle: v.role, image: v.performer.image, el: v }
                                                       : { title: v.name, subtitle: "", image: v.image, el: v });
        const le = listEdit(k), already = [];
        items.forEach((it, i) => { if (U.indexOfElement(kd, le.removes, it.el) >= 0) already.push(i); });
        pickKey = k;
        remover.openFor(kd === "credits" ? "Remove credits" : "Remove primary artist links", items, already);   // Roon uses this text for the composers of several compositions too
    }

    // ---- preferences
    function setPref(k, v) {
        const p = Object.assign({}, prefs);
        if (v === "") delete p[k]; else p[k] = v;
        prefs = p;
    }
    readonly property bool valid: {
        for (const d of defs) {
            const v = edits[d.id];
            if (v === undefined)
                continue;
            if (d.type === "date" && !U.dateOk(String(v)))
                return false;
            if (d.type === "int" && String(v) !== "" && isNaN(Number(v)))
                return false;
            if (d.type === "datetime" && !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}$/.test(String(v)))
                return false;
            if (d.id === "performedBy" && String(v).trim() === "")
                return false;
        }
        return true;
    }

    function save() {
        const out = {};
        for (const d of defs) {
            const v = edits[d.id];
            if (v === undefined)
                continue;
            if (d.type === "strings") {
                out[d.id] = { adds: v.adds, removes: v.removes };
            } else if (d.type === "performers") {
                out[d.id] = { adds: v.adds.map(U.sendPerformer), removes: v.removes.map(U.sendPerformer) };
            } else if (d.type === "credits") {
                const cr = c => ({ performer: U.sendPerformer(c.performer || {}), role: c.role });
                out[d.id] = { adds: v.adds.map(cr), removes: v.removes.map(cr) };
            } else if (d.type === "int") {
                const n = parseInt(v);
                if (!isNaN(n))
                    out[d.id] = n;
            } else {
                out[d.id] = v;
            }
        }
        const a = { kind: info.kind, oids: oids, fields: out };
        if (Object.keys(prefs).length > 0) a.prefs = prefs;
        if (importDate !== "") a.importDate = importDate;
        Roon.muse("editSave", a);
        saving = true;
        saveTimer.restart();
    }
    function clearEdits() { edits = ({}); prefs = ({}); importDate = ""; }
    // The leave guard ("Confirm"): fn runs when it is fine to go on, the unsaved changes are given up then.
    function leave(fn) {
        if (!dirty) {
            fn();
            return;
        }
        leaveThen = fn;
        leaveAsked = true;
    }
    function closeEditor() { clearEdits(); close(); }
    function cancel() { leave(() => close()); }
    function askRevert() {}
    onInfoChanged: {
        if (ready && info.page === "Options" && !saving)
            tab = "options";
        if (saving && ready) {
            saving = false;
            clearEdits();
            close();
        }
    }
    Timer { id: saveTimer; interval: 10000; onTriggered: root.saving = false }
    onClosed: { asked = false; saving = false; clearEdits(); Roon.muse("editClear"); Roon.muse("editPickerClear"); }

    // ---- hooks for the screenshots and the call checks
    // "ctx@shotMultiEdit@track~7000,7001~tab~dialog": tab edit | prefs | options; dialog: credits-add credits-remove artist-remove leave all.
    // "n1000" in place of the oids opens a selection of 1000 items (the many mode).
    property string shotDialog: ""
    function shot(spec) {
        const p = String(spec || "track~7000,7001").split("~");
        let list = (p[1] || "7000,7001").split(",");
        if (/^n\d+$/.test(list[0]))
            list = Array.from({ length: Number(list[0].substring(1)) }, (_, i) => String(7000 + i));
        openFor(p[0] || "track", { oids: list });
        if (p[2] === "options" || p[2] === "prefs")
            tab = p[2];
        shotDialog = p[3] || "";
        shotTimer.restart();
    }
    Timer {
        id: shotTimer
        interval: 700
        onTriggered: {
            const d = root.shotDialog;
            root.shotDialog = "";
            if (d === "credits-add") { root.pickMode = "credit"; artistPicker.openFor(); }
            else if (d === "artist-add") { root.pickMode = "performers"; root.pickKey = "mainPerformers"; artistPicker.openFor(); }
            else if (d === "credits-remove") root.removeObjects("credits");
            else if (d === "artist-remove") root.removeObjects("mainPerformers");
            else if (d === "leave") { root.setEdit(root.isAlbum ? "version" : "performanceLocation", "Live"); root.cancel(); }
            else if (d === "edited") root.runEdits();
            else if (d === "all") { root.runEdits(); root.save(); }
        }
    }
    function runEdits() {
        if (isAlbum) {
            setEdit("version", "Live"); setEdit("releaseDate", "2023-01"); setEdit("compilation", true); setEdit("country", "Japan");
            listAdd("genres", "City Pop"); listRemove("genres", "Vocaloid"); listAdd("labels", "Sony Music");
            listAdd("mainPerformers", { id: "1003", name: "オッカ", oid: "27362", image: "" });
            listRemove("credits", (unit("credits").values || [])[0]);
            setPref("title", "file"); setPref("labels", "meta"); setPref("mainImage", "base"); setPref("trackImportDate", "creation");
        } else {
            setEdit("mediaNumber", "2"); setEdit("live", true); setEdit("performanceLocation", "Tokyo"); setEdit("performanceEndDate", "2020-05-01");
            listAdd("credits", { performer: { id: "1003", name: "オッカ", oid: "27362", image: "" }, role: "Composer" });
            listRemove("credits", (unit("credits").values || [])[1]);
            setPref("title", "meta"); setPref("live", "file"); importDate = "creation";
        }
        if (isWork) {
            setEdit("period", "Baroque"); setEdit("form", "Sonata"); setEdit("compositionStartDate", "1717"); setEdit("compositionEndDate", "1720-05");
            listAdd("composers", { id: "1003", name: "オッカ", oid: "27362", image: "" });
        }
    }
    // Compatibility with the old test hook: set one of everything, save, press every options button.
    function runCalls() {
        runEdits();
        save();
        Roon.muse("libHide", { kind: info.kind, oids: oids, hide: true });
        Roon.muse("libHide", { kind: info.kind, oids: oids, hide: false });
        for (const op of ["libReScan", "libReIdentify", "libReAnalyze"])
            Roon.muse(op, { kind: info.kind, oids: oids });
        Roon.muse("previewDelete", { kind: info.kind, oids: oids });
    }

    title: isAlbum ? "Album editor" : isWork ? "Composition editor" : "Track editor"
    preferredWidth: Kirigami.Units.gridUnit * 36
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    showCloseButton: !dirty
    closePolicy: dirty ? Controls.Popup.NoAutoClose : (Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside)
    footerActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.cancel() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: root.ready && root.dirty && root.valid && !root.saving
            onTriggered: root.save()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !root.ready && !root.info.failed; running: visible }
        Controls.Label {
            Layout.fillWidth: true
            visible: !!root.info.failed
            text: "Couldn't load the editor."
            color: Kirigami.Theme.negativeTextColor
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: root.ready
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: root.info.header ? (root.info.header.title || "") : ""
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            PageTabs {
                Layout.fillWidth: true
                tabs: root.tabs
                font: root.sheet ? Ui.smallFont : Kirigami.Theme.defaultFont
                currentId: root.tabId
                onSelected: id => { if (id !== root.tabId) root.leave(() => { root.clearEdits(); root.tab = id; }); }
            }

            // ------------------------------------------------------------ Edit tracks / Edit albums
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.tabId === "edit" && !root.many
                spacing: Kirigami.Units.gridUnit * 0.9
                Kirigami.Heading { Layout.fillWidth: true; level: 4; text: "Edit " + root.count + " " + root.noun }
                Repeater {
                    model: root.defs
                    delegate: MultiField {
                        required property var modelData
                        Layout.fillWidth: true
                        host: root
                        def: modelData
                        onAddPerformer: { root.pickMode = "performers"; root.pickKey = modelData.id; artistPicker.openFor(); }
                        onAddCredit: { root.pickMode = "credit"; artistPicker.openFor(); }
                        onRemoveObjects: root.removeObjects(modelData.id)
                    }
                }
                // Tracks: the import date can be taken from the files.
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !root.isAlbum && !!root.info.importDate
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Import date"; font.weight: Font.DemiBold; visible: root.fields.importDate === undefined }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Button {
                            flat: true
                            checkable: true
                            enabled: !!(root.info.importDate && root.info.importDate.fromCreation)
                            checked: root.importDate === "creation"
                            text: "Set from file creation date"
                            onClicked: root.importDate = root.importDate === "creation" ? "" : "creation"
                        }
                        Controls.Button {
                            flat: true
                            checkable: true
                            enabled: !!(root.info.importDate && root.info.importDate.fromModification)
                            checked: root.importDate === "modification"
                            text: "Set from file modification date"
                            onClicked: root.importDate = root.importDate === "modification" ? "" : "modification"
                        }
                    }
                }
            }

            // ------------------------------------------------------------ Metadata preference
            PreferencesPanel {
                Layout.fillWidth: true
                visible: root.tabId === "prefs"
                kind: root.isAlbum ? "album" : "track"
                count: root.count
                withTracks: true
                withDiscs: Roon.coreFeatures.displayDiscMetadata === true
                prefs: root.prefs
                onSetPref: (key, v) => root.setPref(key, v)
                onClearPref: key => root.setPref(key, "")
            }

            // ------------------------------------------------------------ Album options / Track options
            EditOptions {
                Layout.fillWidth: true
                visible: root.tabId === "options"
                host: root
                kind: root.isAlbum ? "album" : root.isWork ? "work" : "track"
                oids: root.oids
                single: false
                hasFile: true
                canRevert: false
            }
        }
    }

    ArtistPicker {
        id: artistPicker
        onChosen: p => root.pickedPerformer(p)
        onCreateRequested: createArtist.openFor()
    }
    CreateArtistDialog { id: createArtist; onCreated: name => root.pickedPerformer({ id: "", name: name, oid: "", image: "" }) }
    RolePicker { id: rolePicker; onChosen: role => root.listAdd("credits", { performer: root.pendingPerformer, role: role, type: 0 }) }
    RemoveObjectsPicker { id: remover; onDone: els => root.setRemoves(root.pickKey, els) }

    Kirigami.PromptDialog {
        title: "Confirm"
        subtitle: "Are you sure you want to leave without saving your changes?"
        visible: root.leaveAsked
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: { root.leaveAsked = false; const f = root.leaveThen; root.leaveThen = null; root.clearEdits(); if (f) f(); }
        onClosed: root.leaveAsked = false
    }
}
