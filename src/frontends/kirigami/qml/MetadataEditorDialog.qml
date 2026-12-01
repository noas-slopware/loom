import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Album editor / Track editor (Edit album… / Edit track… in the ⋯ menus, Ctrl+I on an album).
// Loads editInfo (editLoad), edits title / version / dates / genres (album) or title / performance
// dates (track), hidden and pick, and sends only what changed (editSave). "Prefer file data" per
// field sends pref "file"; Revert edits sends pref "meta" for every field that has an edit.
// Cancel and closing send editClear. Roon's texts.
SheetDialog {
    id: root

    readonly property var info: Roon.editInfo || ({})
    property string kind: "album"
    property string oid: ""
    readonly property bool isAlbum: kind === "album"
    readonly property bool ready: !!info.oid && String(info.oid) === oid && !info.loading && !info.failed
    property var draft: ({})
    property var changed: ({})
    property bool revertAsked: false
    function shotConfirm() { images.shotConfirm(); }

    readonly property var textFields: isAlbum
        ? [{ id: "title", label: "Title" }, { id: "version", label: "Version" },
           { id: "originalReleaseDate", label: "Original release date", date: true }, { id: "releaseDate", label: "Release date", date: true }]
        : [{ id: "title", label: "Title" },
           { id: "performanceStartDate", label: "Performance start date", date: true }, { id: "performanceEndDate", label: "Performance end date", date: true }]

    // Screenshot hook: scroll the editor to its end ("Your file").
    function shotBottom() {
        const f = root.contentItem ? root.contentItem.contentItem : null;
        if (f && f.contentHeight) f.contentY = Math.max(0, f.contentHeight - f.height);
    }
    function openFor(k, o) {
        kind = k;
        oid = String(o || "");
        draft = ({});
        changed = ({});
        revertAsked = false;
        Roon.muse("editLoad", { kind: k, oid: oid });
        if (ready)
            load();
        open();
    }
    function unit(f) { return info[f] || ({}); }
    function load() {
        const d = {};
        for (const f of textFields) {
            const u = unit(f.id);
            d[f.id] = { value: u.value !== undefined && u.value !== null ? String(u.value) : "", pref: u.preference || "edit" };
        }
        d.hidden = !!info.hidden;
        d.pick = !!info.pick;
        d.genres = isAlbum ? ((info.genres && info.genres.values) || []).slice() : [];
        draft = d;
        changed = ({});
    }
    onInfoChanged: if (ready) load()
    onReadyChanged: if (ready) load()
    onClosed: { Roon.muse("editClear"); if (isAlbum) images.clear(); }
    function setField(f, value) {
        const d = Object.assign({}, draft), c = Object.assign({}, changed);
        d[f] = Object.assign({}, d[f], { value: value, pref: "edit" });
        c[f] = true;
        draft = d;
        changed = c;
    }
    function setPref(f, pref) {
        const d = Object.assign({}, draft), c = Object.assign({}, changed);
        const u = unit(f);
        d[f] = { value: pref === "file" ? String(u.file || "") : pref === "meta" ? String(u.meta || "") : String(u.edit || u.value || ""), pref: pref };
        c[f] = true;
        draft = d;
        changed = c;
    }
    function setFlag(f, v) {
        const d = Object.assign({}, draft), c = Object.assign({}, changed);
        d[f] = v;
        c[f] = true;
        draft = d;
        changed = c;
    }
    function dateOk(s) { return s === "" || /^\d{4}(-\d{2}(-\d{2})?)?$/.test(s); }
    readonly property bool valid: {
        for (const f of textFields)
            if (f.date && draft[f.id] && !dateOk(String(draft[f.id].value || "")))
                return false;
        return !!(draft.title && String(draft.title.value).trim() !== "");
    }
    readonly property bool dirty: Object.keys(changed).length > 0
    function save() {
        const fields = {};
        for (const f of textFields) {
            if (!changed[f.id])
                continue;
            const x = draft[f.id];
            fields[f.id] = x.pref === "edit" ? { pref: "edit", value: x.value } : { pref: x.pref };
        }
        if (changed.genres) fields.genres = { values: draft.genres };
        if (changed.hidden) fields.hidden = !!draft.hidden;
        if (changed.pick) fields.pick = { pref: "edit", value: !!draft.pick };
        Roon.muse("editSave", { kind: kind, oid: oid, fields: fields });
        changed = ({});
    }
    function revertEdits() {
        const fields = {};
        for (const f of textFields)
            if (unit(f.id).hasEdit)
                fields[f.id] = { pref: "meta" };
        Roon.muse("editSave", { kind: kind, oid: oid, fields: fields });
        revertAsked = false;
    }

    title: isAlbum ? "Album editor" : "Track editor"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Revert edits"
            icon.name: "edit-undo"
            enabled: root.ready && ["title", "version", "originalReleaseDate", "releaseDate", "performanceStartDate", "performanceEndDate"].some(f => !!root.unit(f).hasEdit)
            onTriggered: root.revertAsked = true
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: root.ready && root.dirty && root.valid; onTriggered: root.save() }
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
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: (root.info.header && root.info.header.title || "") + (root.info.header && root.info.header.performedBy ? " · " + root.info.header.performedBy : "")
                elide: Text.ElideRight
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.Label {
                Layout.fillWidth: true
                text: "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here."
                wrapMode: Text.Wrap
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            Repeater {
                model: root.textFields
                delegate: ColumnLayout {
                    id: fld
                    required property var modelData
                    readonly property var u: root.unit(modelData.id)
                    readonly property var d: root.draft[modelData.id] || ({ value: "", pref: "edit" })
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    spacing: 0
                    Controls.Label { text: fld.modelData.label; font.weight: Font.DemiBold }
                    Controls.TextField {
                        Layout.fillWidth: true
                        text: fld.d.value
                        enabled: fld.d.pref === "edit"
                        placeholderText: fld.modelData.date ? "YYYY, YYYY-MM or YYYY-MM-DD" : ""
                        inputMethodHints: fld.modelData.date ? Qt.ImhDigitsOnly : Qt.ImhNone
                        onTextEdited: root.setField(fld.modelData.id, text)
                        color: fld.modelData.date && !root.dateOk(text) ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    }
                    Controls.CheckBox {
                        visible: !!fld.u.hasFile
                        text: "Prefer file data"
                        checked: fld.d.pref === "file"
                        onToggled: root.setPref(fld.modelData.id, checked ? "file" : "edit")
                    }
                }
            }
            // Genres (album): the set the editor ends with.
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.isAlbum
                Layout.topMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { text: "Genres"; font.weight: Font.DemiBold }
                Flow {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: root.draft.genres || []
                        delegate: Kirigami.Chip {
                            required property string modelData
                            text: modelData
                            onRemoved: root.setFlag("genres", (root.draft.genres || []).filter(g => g !== modelData))
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Controls.TextField {
                        id: genreField
                        Layout.fillWidth: true
                        placeholderText: "Search for genre"
                        onAccepted: addGenre.clicked()
                    }
                    Controls.Button {
                        id: addGenre
                        icon.name: "list-add"
                        text: "Add"
                        enabled: genreField.text.trim() !== "" && (root.draft.genres || []).indexOf(genreField.text.trim()) < 0
                        onClicked: { root.setFlag("genres", (root.draft.genres || []).concat([genreField.text.trim()])); genreField.text = ""; }
                    }
                }
            }
            AlbumImagesSection {
                id: images
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                visible: root.isAlbum
                oid: root.isAlbum && root.ready ? root.oid : ""
            }
            // Your file (local files only): rescan, re-identify, re-analyze, with Roon's descriptions.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                visible: !!root.unit("title").hasFile
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { text: "Your file"; font.weight: Font.DemiBold }
                Repeater {
                    model: [
                        { op: "libReScan", icon: "view-refresh", album: "Rescan album", track: "Rescan track",
                          albumText: "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album.",
                          trackText: "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder." },
                        { op: "libReIdentify", icon: "edit-find", album: "Re-identify album", track: "Re-identify track",
                          albumText: "Tries to match these albums to Roon's database, just like a new import. This will not affect any edits you've made previously.",
                          trackText: "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously." },
                        { op: "libReAnalyze", icon: "tools-check-spelling", album: "Re-analyze album", track: "Re-analyze track",
                          albumText: "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.",
                          trackText: "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." }
                    ]
                    delegate: RowLayout {
                        id: fileRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Button {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 10
                            icon.name: fileRow.modelData.icon
                            text: root.isAlbum ? fileRow.modelData.album : fileRow.modelData.track
                            onClicked: Roon.muse(fileRow.modelData.op, { kind: root.kind, oids: [root.oid] })
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: root.isAlbum ? fileRow.modelData.albumText : fileRow.modelData.trackText
                            wrapMode: Text.Wrap
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
            // Delete tracks / Delete albums (Roon's options tab): the delete flow, with its preview and its "are you sure".
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.largeSpacing
                Controls.Button {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 10
                    icon.name: "edit-delete"
                    text: root.isAlbum ? "Delete album" : "Delete track"
                    onClicked: { const k = root.kind, o = root.oid; root.close(); Roon.muse("previewDelete", { kind: k, oids: [o] }); }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    text: "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Roon library."
                    wrapMode: Text.Wrap
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            Controls.Switch {
                text: "Hidden"
                checked: !!root.draft.hidden
                onToggled: root.setFlag("hidden", checked)
            }
            Controls.Switch {
                text: "Pick"
                checked: !!root.draft.pick
                onToggled: root.setFlag("pick", checked)
            }
        }
    }

    Kirigami.PromptDialog {
        title: "Revert edits"
        subtitle: "Are you sure you want to revert this metadata back to its original state?"
        visible: root.revertAsked
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: root.revertEdits()
        onClosed: root.revertAsked = false
    }
}
