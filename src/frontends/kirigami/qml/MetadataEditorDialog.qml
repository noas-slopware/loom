import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's album, track, artist, composer and composition editors (dialog_edit_albums / _tracks / _performers / _works), opened from the item
// menu's "Edit..." (ContextMenuSheet.openFor(kind, oid)) and Ctrl+I. editLoad fills Roon.editInfo; its `order` says which fields the Core
// sent, each a layered unit or a list (editors/EditField.qml). The state of the open editor is editors/EditSession.qml: only what differs
// from what was loaded goes out with Save (editSave {kind, oid, fields, discs?, importDate?}).
// Tabs for albums and tracks: "Edit album" / "Edit track", "Metadata preference", "Album options" / "Track options"; compositions have
// Edit and Options, artists and composers only the fields. Leaving with unsaved changes asks "Confirm".
SheetDialog {
    id: root

    readonly property var info: Roon.editInfo || ({})
    property string kind: "album"
    property string oid: ""
    readonly property bool isAlbum: kind === "album"
    readonly property bool isTrack: kind === "track"
    readonly property bool isWork: kind === "work"
    readonly property bool isPerformer: kind === "artist" || kind === "composer"
    readonly property bool hasTabs: isAlbum || isTrack || isWork
    readonly property bool ready: !!info.oid && String(info.oid) === oid && info.kind === kind && !info.loading && !info.failed
    property string tab: "edit"               // edit | prefs | options
    property bool leaveAsked: false
    property var leaveThen: null
    property bool saving: false
    property bool helpAsked: false
    property string pickMode: "credit"        // what the artist picker is for: "credit" | "performers"
    property string pickKey: ""
    property var pendingPerformer: null

    readonly property var revertRows: info.revert || []
    readonly property string noun: isAlbum ? "album" : isTrack ? "track" : isWork ? "composition" : "artist"
    readonly property var tabs: !hasTabs ? [] : [
        { id: "edit", label: isAlbum ? "Edit album" : isTrack ? "Edit track" : "Edit composition" },
        { id: "prefs", label: "Metadata preference", visible: isAlbum || isTrack },
        { id: "options", label: isAlbum ? "Album options" : isTrack ? "Track options" : "Composition options" }
    ]

    EditSession { id: sess; info: root.ready ? root.info : ({}); kind: root.kind; oid: root.oid }

    function openFor(k, o) {
        kind = k;
        oid = String(o || "");
        sess.reset();
        tab = "edit";
        leaveAsked = false;
        saving = false;
        Roon.muse("editLoad", { kind: k, oid: oid });
        open();
    }
    // The leave guard: unsaved changes ask "Confirm" first; fn runs when it is fine to go on (the edits are given up then).
    function leave(fn) {
        if (!sess.dirty) {
            fn();
            return;
        }
        leaveThen = fn;
        leaveAsked = true;
    }
    function closeEditor() { sess.reset(); close(); }
    function cancel() { leave(() => close()); }
    function askRevert() { revert.openFor(kind, oid, revertRows); }
    function save() {
        Roon.muse("editSave", sess.buildSave());
        saving = true;
        saveTimer.restart();
    }
    // The Core's reload after a save closes the editor, as Roon's Save does; a save it refused leaves the editor as it is.
    onInfoChanged: if (saving && ready) { saving = false; sess.reset(); close(); }
    onClosed: { saving = false; Roon.muse("editClear"); Roon.muse("editPickerClear"); if (isAlbum) images.clear(); }
    Timer { id: saveTimer; interval: 10000; onTriggered: root.saving = false }

    // Credits and primary artist links, in the order Roon asks: artist picker, then role picker.
    function editCredits(key) { credits.openFor(sess.unit(key).values || [], sess.listValues(key), noun === "track" ? "track" : "album"); }
    function addPerformer(key) { pickMode = "performers"; pickKey = key; artistPicker.openFor(); }
    function pickedPerformer(p) {
        if (pickMode === "performers") {
            sess.listAdd(pickKey, p);
            return;
        }
        pendingPerformer = p;
        rolePicker.openFor();
    }
    function pickImage(key) { pickKey = key; image.openFor(); }

    // ---- screenshot hooks: "ctx@shotEditor@kind~oid~tab~dialog" (tab edit | prefs | options; dialog: revert credits artist role create
    // image discs disc identify leave help gallery all)
    property string shotDialog: ""
    function shot(spec) {
        const p = String(spec || "album~14129").split("~");
        // "genre~Vocaloid~parent|text|error": the Genres editor (its own file) for the screenshots.
        if (p[0] === "genre") {
            shotGenre.openFor((p[1] || "Vocaloid") + (p[2] ? "~" + p[2] : ""));
            return;
        }
        openFor(p[0] || "album", p[1] || "14129");
        tab = p[2] === "options" || p[2] === "prefs" ? p[2] : "edit";
        shotDialog = p[3] || "";
        shotTimer.restart();
    }
    function shotConfirm() { images.shotConfirm(); }
    // Scroll the editor to its end.
    function shotBottom() {
        const f = root.contentItem ? root.contentItem.contentItem : null;
        if (f && f.contentHeight) f.contentY = Math.max(0, f.contentHeight - f.height);
    }
    Timer {
        id: shotTimer
        interval: 700
        onTriggered: {
            const d = root.shotDialog;
            root.shotDialog = "";
            if (d === "revert") root.askRevert();
            else if (d === "credits") root.editCredits("credits");
            else if (d === "artist") { root.pickMode = "performers"; root.pickKey = "mainPerformers"; artistPicker.openFor(); }
            else if (d === "role") rolePicker.openFor();
            else if (d === "create") createArtist.openFor();
            else if (d === "image") root.pickImage("mainImage");
            else if (d === "type-genres") sess.typeAhead = { genres: "Voc" };
            else if (d === "type-labels") sess.typeAhead = { labels: "Ind" };
            else if (d === "type-countries") { sess.setUnit("country", "edit"); sess.typeAhead = { country: "Ja" }; }
            else if (d === "type-places") { sess.setUnit("birthPlace", "edit"); sess.typeAhead = { birthPlace: "Os" }; }
            else if (d === "imagefile") { sess.setUnit("mainImage", "edit"); root.pickKey = "mainImage"; image.takeFile("file:///tmp/cover-test.jpg", "x"); root.save(); }
            else if (d === "imagebad") { root.pickKey = "mainImage"; image.openFor(); image.takeFile("file:///tmp/notes.txt", "x"); }
            else if (d === "imagepaste") { root.pickKey = "mainImage"; image.openFor(); image.pasteUrl(); }
            else if (d.indexOf("imageurl=") === 0) { sess.setUnit("mainImage", "edit"); root.pickKey = "mainImage"; image.openFor(); image.pasteUrl("http://" + d.substring(9).replace("!", ":")); shotSaveTimer.start(); }
            else if (d === "discs") discs.openFor(sess);
            else if (d === "disc") { discs.openFor(sess); discs.shotEditor(); }
            else if (d === "identify") { discs.openFor(sess); discs.shotIdentify(); }
            else if (d === "labeladd") { sess.listAdd("labels", "Extra label"); root.save(); }
            else if (d === "identifysearch") { discs.openFor(sess); discs.shotIdentifySearch(); }
            else if (d === "help") root.helpAsked = true;
            else if (d === "gallery") images.shotConfirm();
            else if (d === "leave") { sess.setUnit("title", "edit", "Edited title"); root.leave(() => {}); }
            else if (d === "edited") root.shotEdits();
            else if (d === "all") root.runAll();
        }
    }
    Timer { id: shotSaveTimer; interval: 800; onTriggered: root.save() }
    // Some edits in a few fields (the Save button, the changed marks).
    function shotEdits() {
        if (isAlbum) {
            sess.setUnit("title", "edit", "好きになったのは×××でした (Live)");
            sess.setUnit("releaseDate", "edit", "2026-10");
            sess.setUnit("country", "meta");
            sess.setUnit("compilation", "edit", true);
            sess.listAdd("genres", "City Pop");
        } else if (isTrack) {
            sess.setUnit("title", "edit", "Moonlight (Live)");
            sess.setUnit("performanceEndDate", "edit", "2025-04-02");
            sess.setUnit("live", "edit", true);
        } else if (isWork) {
            sess.setUnit("title", "edit", "Piano Sonata No. 14 (Moonlight)");
            sess.setUnit("form", "edit", "");
        } else {
            sess.setUnit("name", "edit", "ちょこ (choko)");
            sess.setUnit("country", "edit", "Austria");
        }
    }
    // Test hook: change one of everything, save, press the Options buttons (the mock logs the calls).
    function runAll() {
        shotEdits();
        if (isAlbum) {
            const cr = sess.unit("credits").values || [];
            sess.listRemove("credits", cr[0]);
            sess.listAdd("credits", { performer: { id: "", name: "New Person", oid: "", image: "" }, role: "Mixing", type: 0 });
            sess.listAdd("mainPerformers", { id: "1003", name: "オッカ", oid: "27362", image: "" });
            sess.listAdd("mainPerformers", { id: "", name: "Created Artist", oid: "", image: "" });
            sess.setLabelsPref("labels", "meta");
            sess.setUnit("originalReleaseDate", "edit", "");
            sess.setUnit("performanceGrouping", "edit");
            sess.uploadImage("mainImage", { path: "/tmp/cover-test.jpg" });
            sess.setDisc(1, { title: { pref: "edit", value: "Disc One" } });
            sess.setDisc(2, { link: "identify", memberAlbumId: "4952382", memberTitle: "Bonus Disc" });
        } else if (isTrack) {
            sess.importMode = "creation";
            sess.listAdd("credits", { performer: { id: "1003", name: "オッカ", oid: "27362", image: "" }, role: "Composer", type: 1 });
        } else if (isPerformer) {
            sess.setUnit("type", "edit", "Group");
            sess.setUnit("birthDate", "edit", "1990-01-02");
            sess.listAdd("genres", "City Pop");
            sess.uploadImage("mainImage", { path: "/tmp/photo-test.png" });
        } else {
            sess.listAdd("composers", { id: "", name: "Created Composer", oid: "", image: "" });
            sess.setUnit("period", "edit", "Romantic");
        }
        save();
    }

    title: isAlbum ? "Album editor" : isTrack ? "Track editor" : isWork ? "Composition editor" : "Artist editor"
    preferredWidth: Kirigami.Units.gridUnit * 36
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    showCloseButton: !sess.dirty
    closePolicy: sess.dirty ? Controls.Popup.NoAutoClose : (Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside)
    customFooterActions: [
        Kirigami.Action {
            text: "Revert edits..."
            icon.name: "edit-undo"
            visible: root.ready && root.revertRows.length > 0 && root.tab !== "options"
            onTriggered: root.askRevert()
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.cancel() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: root.ready && sess.dirty && sess.valid && !root.saving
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

            // The header: the cover (or photo), the title and the album artists.
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                visible: !!root.info.header
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                    visible: root.isAlbum || root.isPerformer
                    imageKey: {
                        const u = root.info.mainImage;
                        const o = u ? (u.base || u.meta || u.file || u.edit) : null;
                        return o && o.key ? String(o.key) : "";
                    }
                    round: root.isPerformer
                    fallbackIcon: root.isPerformer ? "user" : "media-optical-audio"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.info.header ? (root.info.header.title || "") : ""
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: !!(root.info.header && root.info.header.performedBy)
                        text: root.info.header ? (root.info.header.performedBy || "") : ""
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }

            PageTabs {
                Layout.fillWidth: true
                visible: root.hasTabs
                tabs: root.tabs
                font: root.sheet ? Ui.smallFont : Kirigami.Theme.defaultFont
                currentId: root.tab
                onSelected: id => { if (id !== root.tab) root.leave(() => { sess.reset(); root.tab = id; }); }
            }

            // ------------------------------------------------------------ Edit
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.tab === "edit"
                spacing: Kirigami.Units.gridUnit * 0.9
                Repeater {
                    model: sess.keys
                    delegate: ColumnLayout {
                        id: cell
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        EditField {
                            Layout.fillWidth: true
                            session: sess
                            fieldKey: cell.modelData
                            onEditCredits: root.editCredits(cell.modelData)
                            onAddPerformer: root.addPerformer(cell.modelData)
                            onPickImage: root.pickImage(cell.modelData)
                        }
                        // Roon's Art Director box under "Prefer Roon" of an artist's photo.
                        Kirigami.AbstractCard {
                            Layout.fillWidth: true
                            visible: root.isPerformer && cell.modelData === "mainImage" && sess.pref("mainImage") !== "edit"
                            contentItem: ColumnLayout {
                                spacing: Kirigami.Units.smallSpacing
                                Controls.Label { text: "Valence"; font.weight: Font.DemiBold }
                                Controls.Label { Layout.fillWidth: true; text: "Improved artist images with Art Director"; wrapMode: Text.Wrap }
                                Controls.Button {
                                    flat: true
                                    text: "Learn more"
                                    icon.name: "help-about"
                                    onClicked: Qt.openUrlExternally("http://go.roonlabs.com/Roon/ArtDirector")
                                }
                            }
                        }
                    }
                }
                // Box sets: the "Disc metadata" row.
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.isAlbum && (root.info.discs || []).length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Disc metadata"; font.weight: Font.DemiBold }
                    Controls.Label { Layout.fillWidth: true; text: root.info.discStatus || ""; wrapMode: Text.Wrap }
                    Controls.Label { Layout.fillWidth: true; text: root.info.discText || ""; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                    Controls.Button { icon.name: "media-optical"; text: "Edit discs"; onClicked: discs.openFor(sess) }
                }
                AlbumImagesSection {
                    id: images
                    Layout.fillWidth: true
                    visible: root.isAlbum
                    oid: root.isAlbum && root.ready ? root.oid : ""
                }
                Controls.Button {
                    visible: root.isAlbum
                    flat: true
                    icon.name: "help-contents"
                    text: "Edit tracks"
                    onClicked: root.helpAsked = true
                }
            }

            // ------------------------------------------------------------ Metadata preference
            PreferencesPanel {
                Layout.fillWidth: true
                visible: root.tab === "prefs"
                kind: root.kind
                count: 1
                withTracks: root.isAlbum
                prefs: {
                    const out = Object.assign({}, sess.trackPrefs), e = sess.edits;
                    for (const k of Object.keys(e))
                        if (e[k].pref && e[k].pref !== "edit")
                            out[k] = e[k].pref;
                    if (sess.importMode !== "")
                        out.importDate = sess.importMode;
                    return out;
                }
                canUse: function (key, v) {
                    if (sess.isTrackPrefKey(key))
                        return true;
                    if (key === "importDate") {
                        const t = sess.unit("importDate");
                        return v === "roon" ? !!t.hasMeta : !!(t.fileTimes && (v === "creation" ? t.fileTimes.fromCreation : t.fileTimes.fromModification));
                    }
                    const u = sess.unit(key);
                    return u.kind !== undefined && (v === "meta" ? !!u.hasMeta : v === "file" ? !!u.hasFile : !!u.canBase);
                }
                onSetPref: (key, v) => {
                    if (sess.isTrackPrefKey(key)) {
                        sess.setTrackPref(key, v);
                        return;
                    }
                    if (key === "importDate" && (v === "creation" || v === "modification")) {
                        sess.importMode = v;
                        return;
                    }
                    if (key === "labels") {
                        sess.setLabelsPref("labels", v);
                        return;
                    }
                    sess.importMode = key === "importDate" ? "" : sess.importMode;
                    sess.setUnit(key === "importDate" ? "importDate" : key, v === "roon" ? "meta" : v);
                }
                onClearPref: key => {
                    if (sess.isTrackPrefKey(key)) {
                        sess.setTrackPref(key, "");
                        return;
                    }
                    if (key === "importDate")
                        sess.importMode = "";
                    if (sess.edits[key])
                        sess.revertUnit(key);
                }
            }

            // ------------------------------------------------------------ Options
            EditOptions {
                Layout.fillWidth: true
                visible: root.tab === "options"
                host: root
                kind: root.kind
                oids: [root.oid]
                single: true
                hasFile: !!sess.unit("title").hasFile
                canRevert: root.revertRows.length > 0
            }
        }
    }

    // ---------------------------------------------------------------- the dialogs the editor opens
    ArtistPicker {
        id: artistPicker
        onChosen: p => root.pickedPerformer(p)
        onCreateRequested: createArtist.openFor()
    }
    CreateArtistDialog { id: createArtist; onCreated: name => root.pickedPerformer({ id: "", name: name, oid: "", image: "" }) }
    RolePicker { id: rolePicker; onChosen: role => credits.addCredit({ performer: root.pendingPerformer, role: role, type: 0 }) }
    CreditsDialog {
        id: credits
        onAddRequested: { root.pickMode = "credit"; artistPicker.openFor(); }
        onDone: values => sess.setList("credits", values)
    }
    ImageDialog { id: image; onChosen: upload => sess.uploadImage(root.pickKey, upload) }
    RevertDialog { id: revert; onReverted: sess.reset() }
    DiscListDialog { id: discs }
    GenreEditorDialog { id: shotGenre }

    // "Confirm": leaving with unsaved changes.
    Kirigami.PromptDialog {
        title: "Confirm"
        subtitle: "Are you sure you want to leave without saving your changes?"
        visible: root.leaveAsked
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: { root.leaveAsked = false; const f = root.leaveThen; root.leaveThen = null; sess.reset(); if (f) f(); }
        onClosed: root.leaveAsked = false
    }
    // The link "Edit tracks" (edit_albums.track_edit_help).
    Kirigami.PromptDialog {
        title: "Edit tracks"
        subtitle: "To Edit tracks in Roon, select them with a right-click (or a long tap on touch) then choose Edit"
        visible: root.helpAsked
        standardButtons: Kirigami.Dialog.Close
        onClosed: root.helpAsked = false
    }
}
