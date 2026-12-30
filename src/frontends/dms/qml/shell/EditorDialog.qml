import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's single editors (edit.broo): "Album editor" (dialog_edit_albums), "Track editor" (dialog_edit_tracks), "Artist editor"
// (dialog_edit_performers, artists and composers) and "Composition editor" (dialog_edit_works). openFor(kind, oid) sends editLoad;
// the fields are editInfo's units in its `order`, each a layered field (Roon / file / edit / best). Albums and tracks have Roon's
// three tabs: "Album options" / "Track options" [Options], "Metadata preference" [Preferences], "Edit album" / "Edit track" [Edit];
// compositions Options and Edit. Leaving a tab or the dialog with changes asks Roon's "Confirm". Save sends editSave with only
// the changed fields; "Revert edits..." picks fields for editRevert.
LoomDialog {
    id: root
    property string kind: "album"
    property string oid
    readonly property var info: Roon.editInfo || ({})
    readonly property bool ready: String(info.oid || "") === oid && info.loading === false && !info.failed && !info.multi
    readonly property bool isAlbum: kind === "album"
    readonly property bool isTrack: kind === "track"
    readonly property bool isPerformer: kind === "artist" || kind === "composer"
    readonly property bool isWork: kind === "work"
    readonly property var header: info.header || ({})
    property string tab: "Edit"
    property var draft: ({})
    property string importFrom: ""      // "creation" | "modification": the import date from the files
    property var discEdits: ({})        // mediaNumber -> disc edit
    property bool confirmRevert: false  // screenshot hook (Main)
    heading: isAlbum ? "Album editor" : isTrack ? "Track editor" : isPerformer ? "Artist editor" : "Composition editor"
    dialogWidth: 680
    readonly property var tabs: isAlbum ? [{ id: "Options", text: "Album options" }, { id: "Preferences", text: "Metadata preference" }, { id: "Edit", text: "Edit album" }]
                              : isTrack ? [{ id: "Options", text: "Track options" }, { id: "Preferences", text: "Metadata preference" }, { id: "Edit", text: "Edit track" }]
                              : isWork ? [{ id: "Options", text: "Options" }, { id: "Edit", text: "Edit" }] : []
    readonly property string word: isAlbum ? "album" : isTrack ? "track" : isWork ? "composition" : "artist"

    function openFor(k, o) {
        kind = k;
        oid = String(o);
        draft = ({}); importFrom = ""; discEdits = ({});
        tab = tabs.length ? tabs[0].id : "Edit";   // Roon opens on the first tab: "Album options" / "Track options" / "Options"
        Roon.muse("editLoad", { kind: k, oid: String(o) });
        if (k === "album") Roon.loadList("genres");
        open();
    }
    onClosed: Roon.muse("editClear", {})
    readonly property bool dirty: Object.keys(draft).length > 0 || importFrom !== "" || Object.keys(discEdits).length > 0
    function setEntry(k, e) { const d = Object.assign({}, draft); if (e === undefined) delete d[k]; else d[k] = e; draft = d; }
    function unit(k) { return info[k] || ({}); }
    function validDate(t) { return t === null || t === undefined || String(t).trim() === "" || /^\s*\d{4}(-\d{1,2}(-\d{1,2})?)?\s*$/.test(t); }
    readonly property bool valid: {
        if (!ready) return false;
        for (const k in draft) {
            const u = info[k] || {}, e = draft[k];
            if (e.pref === "edit" && "value" in e) {
                if (u.required && (e.value === null || String(e.value).trim() === "")) return false;
                if (u.kind === "date" && !validDate(e.value)) return false;
            }
        }
        return true;
    }
    function save() {
        if (!valid) return;
        const args = { kind: kind, oid: oid, fields: draft };
        if (importFrom !== "") args.importDate = importFrom;
        const discs = Object.keys(discEdits).map(m => discEdits[m]);
        if (discs.length) args.discs = discs;
        Roon.muse("editSave", args);
        draft = ({}); importFrom = ""; discEdits = ({});
        close();
    }
    function tryClose() { if (dirty) { leave.get().after = () => root.close(); leave.get().open(); } else close(); }
    function goTab(t) { if (t === tab) return; if (dirty && tab === "Edit") { leave.get().after = () => { root.draft = ({}); root.importFrom = ""; root.tab = t; }; leave.get().open(); } else tab = t; }
    closePolicy: Popup.NoAutoClose
    Shortcut { sequence: "Escape"; enabled: root.visible; onActivated: root.tryClose() }

    // --- header: picture, title, artist; the tabs ------------------------------------------------
    Row {
        visible: root.ready
        width: parent.width
        spacing: Style.spacingM
        CoverArt {
            width: 56; height: 56
            circle: root.isPerformer
            imageKey: { const v = root.unit("mainImage").value; return v && v.key ? v.key : ""; }
            placeholderIcon: root.isPerformer ? "person" : root.isWork ? "music_note" : "album"
            requestSize: 112
            // The preview opens Roon's bigger image dialog.
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: { const v = root.unit("mainImage").value; if (v && v.key) Ui.bigImage(v.key); }
            }
        }
        Column {
            width: parent.width - 56 - Style.spacingM
            anchors.verticalCenter: parent.verticalCenter
            LineText { width: parent.width; text: root.header.title || ""; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; visible: !!root.header.performedBy; text: root.header.performedBy || ""; color: Style.onSurfaceVariant }
        }
    }
    LoadingState { compact: true; visible: !root.ready && !root.info.failed; width: parent.width }
    EmptyState { compact: true; visible: !!root.info.failed && String(root.info.oid || "") === root.oid; width: parent.width; icon: "error"; text: "There was an Unexpected error: " + (root.info.status || "") }
    Flow {
        width: parent.width
        visible: root.ready && root.tabs.length > 0
        spacing: Style.spacingS
        Repeater { model: root.tabs; delegate: LoomChip { required property var modelData; text: modelData.text; selected: root.tab === modelData.id; onClicked: root.goTab(modelData.id) } }
    }

    // --- Edit -----------------------------------------------------------------------------------
    Column {
        id: editCol
        visible: root.ready && root.tab === "Edit"
        width: parent.width
        spacing: Style.spacingS
        Repeater {
            model: root.ready ? (root.info.order || []).filter(k => k !== "hidden" && root.info[k]) : []
            delegate: Loader {
                id: fl
                required property string modelData
                readonly property var u: root.info[modelData] || ({})
                width: editCol.width
                sourceComponent: u.kind === "credits" ? creditsComp : (u.kind === "strings" || u.kind === "performers") ? listComp : unitComp
                Component {
                    id: unitComp
                    LayeredField {
                        unit: fl.u
                        entry: root.draft[fl.modelData]
                        images: fl.modelData === "mainImage" ? root.info.images || [] : []
                        importDate: fl.modelData === "importDate"
                        yes: fl.modelData === "displayDiscMetadata" ? "Display" : "Yes"
                        no: fl.modelData === "displayDiscMetadata" ? "Hide" : "No"
                        onChanged: e => root.setEntry(fl.modelData, e)
                        onSetFromFile: w => root.importFrom = w
                        onAddImage: imageDlg.get().begin(fl.modelData)
                    }
                }
                Component {
                    id: listComp
                    ListField {
                        key: fl.modelData
                        unit: fl.u
                        entry: root.draft[fl.modelData]
                        onChanged: e => root.setEntry(fl.modelData, e)
                        onAddPerformer: { artistPick.get().forKey = fl.modelData; artistPick.get().begin(); }
                    }
                }
                Component {
                    id: creditsComp
                    Rectangle {
                        readonly property var vals: root.draft.credits ? root.draft.credits.values : null
                        readonly property int baseN: (fl.u.base || fl.u.values || []).length
                        readonly property int removedN: vals ? (fl.u.base || []).filter(c => !vals.some(v => (v.performer.id || v.performer.name) === (c.performer.id || c.performer.name) && v.role === c.role)).length : 0
                        readonly property int addedN: vals ? vals.length - (baseN - removedN) : 0
                        implicitHeight: crCol.implicitHeight + Style.spacingM * 2
                        radius: Style.cornerRadiusM
                        color: Style.hostChipSurface
                        Column {
                            id: crCol
                            x: Style.spacingL; y: Style.spacingM; width: parent.width - Style.spacingL * 2
                            LineText { text: fl.u.label || "Credits"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                            LineText { text: parent.parent.baseN === 1 ? "1 credit" : parent.parent.baseN + " credits"; font.pixelSize: Style.fontSizeLarge }
                            LineText { visible: parent.parent.removedN > 0; text: parent.parent.removedN + " removed"; color: Style.error }
                            LineText { visible: parent.parent.addedN > 0; text: parent.parent.addedN === 1 ? "1 credit added" : parent.parent.addedN + " credits added"; color: Style.primary }
                            LinkText { text: "Edit credits"; color: Style.primary; onActivated: credits.get().begin(fl.u.base || [], root.draft.credits ? root.draft.credits.values : null, root.word) }
                        }
                    }
                }
            }
        }
        // Box sets: "Disc metadata" (dialog_edit_discs).
        Rectangle {
            visible: (root.info.discs || []).length > 0
            width: parent.width
            implicitHeight: dmCol.implicitHeight + Style.spacingM * 2
            height: implicitHeight
            radius: Style.cornerRadiusM
            color: Style.hostChipSurface
            Column {
                id: dmCol
                x: Style.spacingL; y: Style.spacingM; width: parent.width - Style.spacingL * 2
                LineText { text: "Disc metadata"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                LineText { text: root.info.discStatus || ""; font.pixelSize: Style.fontSizeLarge }
                LineText { text: root.info.discText || ""; color: Style.onSurfaceVariant }
                LinkText { text: "Edit discs"; color: Style.primary; onActivated: discs.get().open() }
            }
        }
        LinkText { visible: root.isAlbum; text: "Edit tracks"; color: Style.primary; onActivated: tracksHelp.get().open() }
    }

    // --- Metadata preference ----------------------------------------------------------------------
    Column {
        id: prefCol
        visible: root.ready && root.tab === "Preferences"
        width: parent.width
        spacing: 2
        readonly property var keys: root.isAlbum ? ["mainImage", "title", "performedBy", "originalReleaseDate", "releaseDate", "compilation", "labels", "country", "productCode", "catalogNumber"]
                                                 : ["title", "mediaNumber", "trackNumber", "performanceLocation", "performanceStartDate", "performanceEndDate", "live"]
        LineText { width: parent.width; bottomPadding: Style.spacingS; text: "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LineText { text: "Set preference for 1 " + root.word + ":"; font.weight: Style.fontWeightMedium; bottomPadding: Style.spacingXS }
        Repeater {
            model: prefCol.keys.filter(k => !!root.info[k])
            delegate: ListRow {
                id: pr
                required property string modelData
                required property int index
                readonly property var u: root.info[modelData]
                readonly property string cur: root.draft[modelData] ? root.draft[modelData].pref : ""
                // The artwork has a third choice: on a phone the three take a line of their own, under the name.
                readonly property bool stacked: Ui.compact && modelData === "mainImage"
                width: prefCol.width
                height: stacked ? 88 : 52
                interactive: false
                first: index === 0
                LineText { anchors.left: parent.left; anchors.right: pr.stacked ? prClear.left : prOpts.left; anchors.verticalCenter: pr.stacked ? prClear.verticalCenter : parent.verticalCenter; text: pr.modelData === "mainImage" ? "Artwork" : (pr.u ? pr.u.label || "" : "") }
                Row {
                    id: prOpts
                    x: parent.width - width - (prClear.visible && !pr.stacked ? prClear.width + spacing : 0)
                    y: pr.stacked ? parent.height - height - Style.spacingS : (parent.height - height) / 2
                    spacing: Style.spacingXS
                    Repeater {
                        model: (pr.modelData === "mainImage" ? [{ t: "Prefer Roon", p: "meta" }, { t: "Prefer file", p: "file" }, { t: "Prefer best", p: "base" }] : [{ t: "Prefer Roon", p: "meta" }, { t: "Prefer file", p: "file" }])
                        delegate: LoomButton { required property var modelData; variant: pr.cur === modelData.p ? "tonal" : "text"; text: modelData.t; buttonHeight: Style.buttonHeightXS; onClicked: root.setEntry(pr.modelData, { pref: modelData.p }) }
                    }
                }
                LoomIconButton { id: prClear; anchors.right: parent.right; y: pr.stacked ? Style.spacingS : (parent.height - height) / 2
                    visible: pr.cur !== ""; iconName: "check"; tooltipText: "Clear"; buttonSize: 32; onClicked: root.setEntry(pr.modelData, undefined) }
            }
        }
        LineText { visible: root.isTrack && !!root.info.importDate; topPadding: Style.spacingM; text: "Import date"; font.weight: Style.fontWeightMedium }
        Row {
            visible: root.isTrack && !!root.info.importDate
            spacing: Style.spacingXS
            LoomButton { variant: root.importFrom === "modification" ? "tonal" : "text"; text: "Prefer file modification date"; buttonHeight: Style.buttonHeightXS; onClicked: root.importFrom = "modification" }
            LoomButton { variant: root.importFrom === "creation" ? "tonal" : "text"; text: "Prefer file creation date"; buttonHeight: Style.buttonHeightXS; onClicked: root.importFrom = "creation" }
            LoomButton { variant: root.draft.importDate && root.draft.importDate.pref === "meta" ? "tonal" : "text"; text: "Prefer Roon import time"; buttonHeight: Style.buttonHeightXS; onClicked: { root.importFrom = ""; root.setEntry("importDate", { pref: "meta" }); } }
        }
    }

    // --- Options ----------------------------------------------------------------------------------
    Column {
        id: optCol
        visible: root.ready && root.tab === "Options"
        width: parent.width
        spacing: Style.spacingS
        component Option: Column {
            id: op
            property string title
            property string text
            property string button
            property string icon
            signal act
            width: optCol.width
            spacing: 2
            LineText { visible: op.title !== ""; text: op.title; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
            LineText { width: parent.width; text: op.text; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LoomButton { variant: "tonal"; iconName: op.icon; text: op.button; buttonHeight: Style.buttonHeightXS; onClicked: op.act() }
        }
        Option {
            visible: root.isAlbum && !!(root.info.albumOptions && root.info.albumOptions.identify)
            title: "Identify album"
            text: "Search Roon's database to find a better match for This album."
            button: "Identify album"; icon: "manage_search"
            onAct: root.leaveThen(() => { root.close(); wizard.get().begin(root.oid); })
        }
        Option {
            visible: root.isAlbum && !!(root.info.albumOptions && root.info.albumOptions.missingTracks)
            title: "Missing or extra tracks"
            text: "It's possible that some tracks were separated from This album during identification. Don't worry, you can easily find those tracks and group them all together."
            button: "Group tracks"; icon: "playlist_add_check"
            onAct: root.leaveThen(() => { root.close(); albumizer.get().begin({ albums: [root.oid] }); })
        }
        Option {
            visible: root.isTrack
            title: "Group tracks"
            text: "Opens the track grouping editor, where you can confirm the track list and create a new album."
            button: "Group track"; icon: "playlist_add_check"
            onAct: root.leaveThen(() => { root.close(); albumizer.get().begin({ tracks: [root.oid] }); })
        }
        // Roon's "Visibility in Loom": Hide / Unhide act at once and close the editor.
        Option {
            visible: root.isAlbum || root.isTrack
            readonly property bool hidden: !!root.unit("hidden").value
            title: "Visibility in Loom"
            text: hidden ? (root.isAlbum ? "Unhides albums you’ve previously hidden in Loom. To see all hidden albums, visit Settings." : "Unhides tracks you’ve previously hidden in Loom. To see all hidden tracks, visit Settings.")
                         : (root.isAlbum ? "Sets these albums as hidden. By default, hidden albums are not shown in Loom, although this can be changed from Settings." : "Sets these tracks as hidden. Hidden tracks are not shown in Loom by default, although this can be changed from Settings.")
            button: (hidden ? "Unhide " : "Hide ") + root.word
            icon: hidden ? "visibility" : "visibility_off"
            onAct: { Roon.muse("libHide", { kind: root.kind, oids: [root.oid], hide: !hidden }); root.close(); }
        }
        // Roon's "Your file" (local files only): rescan, re-identify, re-analyze, delete.
        Column {
            id: yourFile
            visible: (root.isAlbum || root.isTrack) && !!(root.info.title && root.info.title.hasFile)
            width: parent.width
            spacing: Style.spacingS
            LineText { text: "Your file"; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
            Repeater {
                id: fileOps
                model: [
                    { op: "libReScan", icon: "refresh", album: "Rescan album", track: "Rescan track",
                      albumText: "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album.",
                      trackText: "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder." },
                    { op: "libReIdentify", icon: "manage_search", album: "Re-identify album", track: "Re-identify track",
                      albumText: "Tries to match This album to Roon’s database, just like a new import. This will not affect any edits you’ve made previously.",
                      trackText: "Tries to match these tracks to Roon’s database, just like a new import. This will not affect any edits you’ve made previously." },
                    { op: "libReAnalyze", icon: "graphic_eq", album: "Re-analyze album", track: "Re-analyze track",
                      albumText: "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.",
                      trackText: "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." }
                ]
                delegate: Column {
                    id: fileOp
                    required property var modelData
                    width: yourFile.width
                    spacing: 2
                    LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: fileOp.modelData.icon; text: root.isAlbum ? fileOp.modelData.album : fileOp.modelData.track
                              onClicked: { Roon.muse(fileOp.modelData.op, { kind: root.kind, oids: [root.oid] }); root.close(); } }
                    LineText { width: parent.width; text: root.isAlbum ? fileOp.modelData.albumText : fileOp.modelData.trackText; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                }
            }
            LoomButton { id: deleteBtn; variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "delete_forever"; text: root.isAlbum ? "Delete album" : "Delete track"
                      onClicked: { const k = root.kind, o = root.oid; root.close(); Roon.requestRemoveFromLibrary(k, o); } }
            LineText { width: parent.width; text: "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Loom library."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        LoomButton { variant: "text"; iconName: "undo"; text: "Revert edits..."; buttonHeight: Style.buttonHeightXS; onClicked: revert.get().begin(root.info.revert || []) }
    }
    // Screenshot hook: each "Your file" button once (the mock log shows the calls), Delete last.
    function shotFile() { tab = "Options"; for (let i = 0; i < fileOps.count; i++) Roon.muse(fileOps.model[i].op, { kind: kind, oids: [oid] }); }
    function leaveThen(fn) { if (dirty) { leave.get().after = fn; leave.get().open(); } else fn(); }
    onConfirmRevertChanged: if (confirmRevert) { revert.get().begin(info.revert || []); confirmRevert = false; }

    buttons: [
        LoomButton { id: revBtn; visible: root.ready && root.tab !== "Options"; variant: "text"; text: "Revert edits..."; onClicked: revert.get().begin(root.info.revert || []) },
        Item { width: revBtn.visible ? Math.max(0, root.availableWidth - revBtn.width - cancelBtn.width - saveBtn.width - Style.spacingS * 3) : 0; height: 1 },
        LoomButton { id: cancelBtn; variant: "text"; text: "Cancel"; onClicked: root.tryClose() },
        LoomButton { id: saveBtn; variant: "filled"; text: "Save"; enabled: root.valid && root.dirty; onClicked: root.save() }
    ]

    Lazy {
        id: leave
        ConfirmDialog {
            id: leave
            property var after: null
            heading: "Confirm"
            message: "Are you sure you want to leave without saving your changes?"
            confirmText: "Yes"; cancelText: "No"
            onConfirmed: { root.draft = ({}); root.importFrom = ""; root.discEdits = ({}); if (after) after(); }
        }
    }
    Lazy { id: revert; RevertDialog { onReverted: keys => Roon.muse("editRevert", { kind: root.kind, oid: root.oid, fields: keys }) } }
    Lazy { id: credits; CreditsDialog { onDone: (values, adds, removes) => root.setEntry("credits", { values: values }) } }
    Lazy {
        id: artistPick
        ArtistPicker {
            property string forKey
            onPicked: p => {
                const u = root.info[forKey] || {};
                const cur = root.draft[forKey] ? root.draft[forKey].values : (u.values || u.base || []);
                if (!cur.some(x => (x.id && x.id === p.id) || (!x.id && x.name === p.name))) root.setEntry(forKey, { values: cur.concat([p]) });
            }
        }
    }
    Lazy { id: imageDlg; ImageAddDialog { property string forKey; function begin(k) { forKey = k; open(); } onChosen: up => root.setEntry(forKey, { pref: "edit", upload: up }) } }
    Lazy {
        id: tracksHelp
        LoomDialog {
            id: tracksHelp
            heading: "Edit tracks"
            LineText { width: parent.width; text: "To Edit tracks in Loom, select them with a right-click (or a long tap on touch) then choose Edit"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: tracksHelp.close() } ]
        }
    }
    Lazy { id: discs; DiscsDialog { edits: root.discEdits; onEdited: (m, e) => { const d = Object.assign({}, root.discEdits); d[m] = e; root.discEdits = d; } } }
    Lazy { id: wizard; MetadataWizard {} }
    Lazy { id: albumizer; AlbumizerDialog {} }
    // Screenshot hooks (ShotsC "ed-editor+<what>").
    function hook(h) {
        if (h === "options" || h === "prefs") tab = h === "options" ? "Options" : "Preferences";
        else if (h === "credits") credits.get().begin(unit("credits").base || [], null, word);
        else if (h === "revert") revert.get().begin(info.revert || []);
        else if (h === "discs") discs.get().open();
        else if (h === "image") imageDlg.get().begin("mainImage");
        else if (h === "artistpick") { artistPick.get().forKey = "mainPerformers"; artistPick.get().begin(); }
        else if (h === "leave") { setEntry("title", { pref: "edit", value: "x" }); goTab("Options"); }
        else if (h === "date") setEntry("recordingStartDate", { pref: "edit", value: "2024-05" });
        else if (h === "wizard") { tab = "Options"; wizard.get().begin(oid); }
        else if (h === "albumizer") albumizer.get().begin({ albums: [oid] });
        else if (h.startsWith("az-")) { albumizer.get().begin({ albums: [oid] }); albumizer.get().hook(h.slice(3)); }
        else if (h.startsWith("disc-")) { discs.get().open(); discs.get().hook(h.slice(5)); }
    }
}
