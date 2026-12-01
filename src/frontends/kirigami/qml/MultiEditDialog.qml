import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's editor for several tracks or albums (dialog_edit_tracks / dialog_edit_albums, ⋯ > "Edit..." on a selection):
// every field shows its common value or "Mixed"; saving writes only what was changed (a mixed field you didn't touch is
// left alone). The metadata preference panel sets "prefer Roon / prefer file" for every item. With 1000 or more items
// (`mode: "many"`) Roon opens straight on the options tab, with only the preferences left. Options: rescan, re-identify,
// re-analyze and "Delete tracks" / "Delete albums" (the delete flow). Texts are Roon's where the doc has them.
SheetDialog {
    id: root
    readonly property var info: Roon.editInfo || ({})
    readonly property bool multi: !!info.multi
    readonly property bool isAlbum: info.kind === "album"
    readonly property bool many: info.mode === "many"
    readonly property bool ready: multi && !info.loading && !info.failed && (many || !!info.fields)
    readonly property var fields: info.fields || ({})
    property bool asked: false
    property var edits: ({})              // key -> the value the user set (a string, a number, a bool, or {adds, removes})
    property var prefs: ({})              // key -> "meta" | "file"
    property string importDate: ""
    property int tab: 0
    property bool leaveAsked: false
    readonly property bool dirty: Object.keys(edits).length > 0 || Object.keys(prefs).length > 0 || importDate !== ""

    readonly property var trackDefs: [
        { id: "mediaNumber", label: "Disc", type: "int" },
        { id: "live", label: "Live", type: "bool" }, { id: "pick", label: "Pick", type: "bool" },
        { id: "explicit", label: "Explicit", type: "bool" }, { id: "hidden", label: "Hidden", type: "bool" },
        { id: "performanceLocation", label: "Performance location", type: "text" },
        { id: "performanceStartDate", label: "Performance start date", type: "date" },
        { id: "performanceEndDate", label: "Performance end date", type: "date" }]
    readonly property var albumDefs: [
        { id: "version", label: "Version", type: "text" }, { id: "performedBy", label: "Performed by", type: "text" },
        { id: "country", label: "Country", type: "text" },
        { id: "originalReleaseDate", label: "Original release date", type: "date" }, { id: "releaseDate", label: "Release date", type: "date" },
        { id: "recordingStartDate", label: "Recording start date", type: "date" }, { id: "recordingEndDate", label: "Recording end date", type: "date" },
        { id: "compilation", label: "Compilation", type: "bool" }, { id: "live", label: "Live", type: "bool" },
        { id: "bootleg", label: "Bootleg", type: "bool" }, { id: "pick", label: "Pick", type: "bool" },
        { id: "explicit", label: "Explicit", type: "bool" }, { id: "hidden", label: "Hidden", type: "bool" },
        { id: "genres", label: "Genres", type: "list" }, { id: "labels", label: "Labels", type: "list" }]
    readonly property var defs: isAlbum ? albumDefs : trackDefs
    readonly property var prefDefs: isAlbum
        ? [{ id: "title", label: "Title" }, { id: "performedBy", label: "Performed by" }, { id: "originalReleaseDate", label: "Original release date" },
           { id: "releaseDate", label: "Release date" }, { id: "compilation", label: "Compilation" }, { id: "labels", label: "Labels" },
           { id: "country", label: "Country" }, { id: "productCode", label: "Product code" }, { id: "catalogNumber", label: "Catalog number" }]
        : [{ id: "title", label: "Title" }, { id: "mediaNumber", label: "Disc" }, { id: "trackNumber", label: "Track number" },
           { id: "live", label: "Live" }, { id: "performanceLocation", label: "Performance location" },
           { id: "performanceStartDate", label: "Performance start date" }, { id: "performanceEndDate", label: "Performance end date" }]
    readonly property string noun: isAlbum ? "albums" : "tracks"

    function openFor(kind, selection) {
        asked = true;
        edits = ({});
        prefs = ({});
        importDate = "";
        tab = 0;
        leaveAsked = false;
        Roon.muse("editLoad", Object.assign({ kind: kind }, selection));
        open();
    }
    function unit(k) { return fields[k] || ({}); }
    function dateOk(s) { return s === "" || /^\d{4}(-\d{2}(-\d{2})?)?$/.test(s); }
    function setEdit(k, v) {
        const e = Object.assign({}, edits);
        e[k] = v;
        edits = e;
    }
    function listEdit(k) { return edits[k] || { adds: [], removes: [] }; }
    function listShown(k) {
        const le = listEdit(k);
        return ((unit(k).values || []).filter(v => le.removes.indexOf(v) < 0)).concat(le.adds);
    }
    function listAdd(k, v) {
        const le = listEdit(k), t = String(v).trim();
        if (t === "" || listShown(k).indexOf(t) >= 0)
            return;
        const rem = le.removes.filter(x => x !== t);
        setEdit(k, { adds: (unit(k).values || []).indexOf(t) >= 0 ? le.adds : le.adds.concat([t]), removes: rem });
    }
    function listRemove(k, v) {
        const le = listEdit(k);
        if (le.adds.indexOf(v) >= 0)
            setEdit(k, { adds: le.adds.filter(x => x !== v), removes: le.removes });
        else
            setEdit(k, { adds: le.adds, removes: le.removes.concat([v]) });
    }
    function setPref(k, v) {
        const p = Object.assign({}, prefs);
        if (v === "") delete p[k]; else p[k] = v;
        prefs = p;
    }
    readonly property bool valid: {
        for (const d of defs)
            if (d.type === "date" && edits[d.id] !== undefined && !dateOk(String(edits[d.id])))
                return false;
        return true;
    }
    function save() {
        const out = {};
        for (const d of defs) {
            const v = edits[d.id];
            if (v === undefined)
                continue;
            if (d.type === "list") {
                if (v.adds.length > 0 || v.removes.length > 0)
                    out[d.id] = v;
            } else if (d.type === "int") {
                const n = parseInt(v);
                if (!isNaN(n))
                    out[d.id] = n;
            } else {
                out[d.id] = v;
            }
        }
        const a = { kind: info.kind, oids: info.oids || [], fields: out };
        if (Object.keys(prefs).length > 0) a.prefs = prefs;
        if (importDate !== "") a.importDate = importDate;
        Roon.muse("editSave", a);
        edits = ({});
        prefs = ({});
        importDate = "";
    }
    function cancel() {
        if (dirty) leaveAsked = true;
        else close();
    }
    function ask(op) { Roon.muse(op, { kind: info.kind, oids: info.oids || [] }); }
    function hide(on) { Roon.muse("libHide", { kind: info.kind, oids: info.oids || [], hide: on }); }
    // Test hook: set one of everything, save, then press every options button (the mock logs the calls).
    function runCalls() {
        if (isAlbum) {
            setEdit("version", "Live"); setEdit("releaseDate", "2023-01"); setEdit("compilation", true); setEdit("hidden", false);
            listAdd("genres", "Pop"); listRemove("genres", "Rock"); listAdd("labels", "Sony");
            setPref("title", "file"); setPref("labels", "meta");
        } else {
            setEdit("mediaNumber", "2"); setEdit("live", true); setEdit("performanceLocation", "Tokyo"); setEdit("performanceEndDate", "2020-05-01");
            setPref("title", "meta"); setPref("live", "file"); importDate = "creation";
        }
        save();
        hide(true); hide(false); ask("libReScan"); ask("libReIdentify"); ask("libReAnalyze");
        Roon.muse("previewDelete", { kind: info.kind, oids: info.oids || [] });
    }
    // Hide / Unhide, Rescan, Re-identify, Re-analyze and Delete are for the whole selection at once.
    function deleteAll() {
        const k = info.kind, o = info.oids || [];
        close();
        Roon.muse("previewDelete", { kind: k, oids: o });
    }
    onInfoChanged: if (ready && info.page === "Options") tab = 1
    onClosed: { asked = false; edits = ({}); prefs = ({}); importDate = ""; Roon.muse("editClear"); }

    title: multi && typeof info.title === "string" ? info.title : "Edit"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    showCloseButton: !dirty
    closePolicy: dirty ? Controls.Popup.NoAutoClose : (Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside)
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.cancel() },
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
                text: root.info.header ? (root.info.header.title || "") : ""
                elide: Text.ElideRight
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.TabBar {
                id: tabs
                Layout.fillWidth: true
                currentIndex: root.tab
                onCurrentIndexChanged: root.tab = currentIndex
                Controls.TabButton { text: root.many ? "Metadata preference" : "Metadata" }
                Controls.TabButton { text: root.isAlbum ? "Album options" : "Track options" }
            }

            // ------------------------------------------------------------ metadata
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.tab === 0
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.many ? [] : root.defs
                    delegate: ColumnLayout {
                        id: fld
                        required property var modelData
                        readonly property var u: root.unit(modelData.id)
                        readonly property bool edited: root.edits[modelData.id] !== undefined
                        Layout.fillWidth: true
                        Layout.topMargin: Kirigami.Units.smallSpacing
                        spacing: 0
                        Controls.Label { visible: fld.modelData.type !== "bool"; text: fld.modelData.label; font.weight: Font.DemiBold }
                        Controls.TextField {
                            Layout.fillWidth: true
                            visible: fld.modelData.type === "text" || fld.modelData.type === "date" || fld.modelData.type === "int"
                            text: fld.edited ? String(root.edits[fld.modelData.id]) : fld.u.mixed ? "" : (fld.u.value === undefined || fld.u.value === null ? "" : String(fld.u.value))
                            placeholderText: fld.u.mixed ? "Mixed" : "No value set"
                            inputMethodHints: fld.modelData.type === "text" ? Qt.ImhNone : Qt.ImhDigitsOnly
                            onTextEdited: root.setEdit(fld.modelData.id, text)
                            color: fld.modelData.type === "date" && !root.dateOk(text) ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                        }
                        Controls.CheckBox {
                            id: box
                            visible: fld.modelData.type === "bool"
                            text: fld.modelData.label + (fld.u.mixed && !fld.edited ? " (Mixed)" : "")
                            readonly property int want: fld.edited ? (root.edits[fld.modelData.id] ? Qt.Checked : Qt.Unchecked)
                                                      : fld.u.mixed ? Qt.PartiallyChecked : (fld.u.value ? Qt.Checked : Qt.Unchecked)
                            Binding { target: box; property: "checkState"; value: box.want }
                            onClicked: root.setEdit(fld.modelData.id, box.want !== Qt.Checked)
                        }
                        // Genres and labels: only what is added or taken away goes out; what the albums have is shown for reference.
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: fld.modelData.type === "list"
                            spacing: Kirigami.Units.smallSpacing
                            Flow {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing
                                Repeater {
                                    model: fld.modelData.type === "list" ? root.listShown(fld.modelData.id) : []
                                    delegate: Kirigami.Chip {
                                        required property string modelData
                                        text: modelData
                                        onRemoved: root.listRemove(fld.modelData.id, modelData)
                                    }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Controls.TextField {
                                    id: listField
                                    Layout.fillWidth: true
                                    placeholderText: fld.modelData.id === "genres" ? "Search for genre" : "Add a label"
                                    onAccepted: { root.listAdd(fld.modelData.id, text); text = ""; }
                                }
                                Controls.Button {
                                    icon.name: "list-add"
                                    text: "Add"
                                    enabled: listField.text.trim() !== ""
                                    onClicked: { root.listAdd(fld.modelData.id, listField.text); listField.text = ""; }
                                }
                            }
                        }
                    }
                }
                // Tracks: the import date can be taken from the files.
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    visible: !root.many && !root.isAlbum && !!root.info.importDate
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Import date"; font.weight: Font.DemiBold }
                    Controls.CheckBox {
                        text: "Set from file creation date"
                        enabled: !!(root.info.importDate && root.info.importDate.fromCreation)
                        checked: root.importDate === "creation"
                        onClicked: root.importDate = root.importDate === "creation" ? "" : "creation"
                    }
                    Controls.CheckBox {
                        text: "Set from file modification date"
                        enabled: !!(root.info.importDate && root.info.importDate.fromModification)
                        checked: root.importDate === "modification"
                        onClicked: root.importDate = root.importDate === "modification" ? "" : "modification"
                    }
                }
                // Metadata preference: for every item, which side wins.
                Kirigami.Separator { Layout.fillWidth: true; Layout.topMargin: Kirigami.Units.largeSpacing; visible: !root.many }
                Controls.Label { Layout.topMargin: Kirigami.Units.smallSpacing; text: "Metadata preference"; font.weight: Font.DemiBold }
                Controls.Label {
                    Layout.fillWidth: true
                    text: "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here."
                    wrapMode: Text.Wrap
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                Repeater {
                    model: root.prefDefs
                    delegate: RowLayout {
                        id: prow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Label { Layout.fillWidth: true; text: "Set preference for " + prow.modelData.label; wrapMode: Text.Wrap }
                        Controls.ComboBox {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 9.5
                            model: ["No change", "Prefer Roon data", "Prefer file data"]
                            currentIndex: root.prefs[prow.modelData.id] === "meta" ? 1 : root.prefs[prow.modelData.id] === "file" ? 2 : 0
                            onActivated: idx => root.setPref(prow.modelData.id, idx === 1 ? "meta" : idx === 2 ? "file" : "")
                        }
                    }
                }
            }

            // ------------------------------------------------------------ options
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.tab === 1
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: [
                        { op: "libReScan", icon: "view-refresh", album: "Rescan albums", track: "Rescan tracks",
                          albumText: "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album.",
                          trackText: "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder." },
                        { op: "libReIdentify", icon: "edit-find", album: "Re-identify albums", track: "Re-identify tracks",
                          albumText: "Tries to match these albums to Roon's database, just like a new import. This will not affect any edits you've made previously.",
                          trackText: "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously." },
                        { op: "libReAnalyze", icon: "tools-check-spelling", album: "Re-analyze albums", track: "Re-analyze tracks",
                          albumText: "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.",
                          trackText: "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." }
                    ]
                    delegate: RowLayout {
                        id: orow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Button {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 10
                            icon.name: orow.modelData.icon
                            text: root.isAlbum ? orow.modelData.album : orow.modelData.track
                            onClicked: root.ask(orow.modelData.op)
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: root.isAlbum ? orow.modelData.albumText : orow.modelData.trackText
                            wrapMode: Text.Wrap
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    Controls.Button {
                        icon.name: "view-hidden"
                        text: root.isAlbum ? "Hide albums" : "Hide tracks"
                        onClicked: root.hide(true)
                    }
                    Controls.Button {
                        icon.name: "view-visible"
                        text: root.isAlbum ? "Unhide albums" : "Unhide tracks"
                        onClicked: root.hide(false)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    spacing: Kirigami.Units.largeSpacing
                    Controls.Button {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 10
                        icon.name: "edit-delete"
                        text: root.isAlbum ? "Delete albums" : "Delete tracks"
                        onClicked: root.deleteAll()
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Roon library."
                        wrapMode: Text.Wrap
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
    }

    Kirigami.PromptDialog {
        title: "Unsaved changes"
        subtitle: "Are you sure you want to leave without saving your changes?"
        visible: root.leaveAsked
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: { root.leaveAsked = false; root.edits = ({}); root.prefs = ({}); root.importDate = ""; root.close(); }
        onClosed: root.leaveAsked = false
    }
}
