import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Live Radio station dialogs, Roon's (radiobrowser.broo):
// - dialog_add_or_browse: "Live Radio browser" or "Manually add station";
// - dialog_add_channel "Enter station URL": the URL ("Paste from clipboard"),
//   "Add station" (liveRadioStationAdd {url}: AddChannelByUrl) with Roon's errors in a closable banner;
// - dialog_edit_channel, in create mode ("Add station") after a URL resolves and in edit mode ("Edit station"):
//   Name, Description, Website, Broadcast location, Frequency, Band, Languages, Stream URL (copy), Image
//   ("Remove image"), a reset check mark per field that puts back the received value, Roon's save errors.
//   liveRadioStationEdit {key} loads it, liveRadioStationSave writes it, liveRadioStationClose ends it.
Item {
    id: root
    visible: false
    signal browse
    signal toast(string text)
    property string pendingKey: ""
    property bool expectEditor: false
    readonly property var lr: Roon.liveRadio || ({})
    readonly property var se: lr.stationEdit || ({})

    // A field with Roon's reset check mark (shown once it differs from the received value).
    component Field: Column {
        id: fc
        property alias label: lab.text
        property alias text: tf.text
        property string original: ""
        width: parent ? parent.width : 0
        spacing: 2
        LineText { id: lab; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
        Row {
            width: parent.width
            spacing: Style.spacingXS
            LoomTextField { id: tf; width: parent.width - 44 }
            LoomIconButton { anchors.verticalCenter: parent.verticalCenter; iconName: "check"; tooltipText: "Reset"; visible: tf.text !== fc.original; onClicked: tf.text = fc.original }
        }
    }
    function openMenu(row, anchor) { Ui.itemMenu("station", row.oid || "", anchor, { context: "stationPage", title: row.title || "", key: row.key || "" }); }
    function edit(key) {
        root.pendingKey = String(key || "");
        root.expectEditor = true;
        Roon.muse("liveRadioStationEdit", { key: root.pendingKey });
        Qt.callLater(() => conn.onLiveRadioChanged());
    }
    function add() { chooser.get().open(); }
    function addByUrl() { urlDlg.get().url = ""; Roon.muse("liveRadioAddErrorClear", {}); urlDlg.get().open(); }

    // The editor opens when loomd fills stationEdit for the key we asked for, or for a URL that resolved.
    Connections {
        id: conn
        target: Roon
        function onLiveRadioChanged() {
            const s = root.se;
            if (!editor.shown && s.key && root.expectEditor && (s.mode === "create" || s.key === root.pendingKey)) {
                root.expectEditor = false;
                urlDlg.item?.close();
                editor.get().load(s);
                editor.get().open();
            }
            if (editor.shown && s.saved) {
                editor.item?.close();
            }
        }
    }

    // dialog_add_or_browse.
    Lazy {
        id: chooser
        LoomDialog {
            id: chooser
            heading: "Add station"
            Repeater {
                model: [{ icon: "radio", text: "Live Radio browser", act: "browse" }, { icon: "link", text: "Manually add station", act: "url" }]
                delegate: ListRow {
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: 56
                    first: index === 0; last: index === 1
                    onClicked: { chooser.close(); if (modelData.act === "browse") root.browse(); else root.addByUrl(); }
                    DIcon { id: ci; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: modelData.icon; color: Style.primary }
                    LineText { anchors.left: ci.right; anchors.leftMargin: Style.spacingM; anchors.verticalCenter: parent.verticalCenter; text: modelData.text; font.pixelSize: Style.fontSizeLarge }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: chooser.close() } ]
        }
    }

    // dialog_add_channel.
    Lazy {
        id: urlDlg
        LoomDialog {
            id: urlDlg
            property alias url: urlField.text
            heading: "Enter station URL"
            dialogWidth: 520
            onOpened: urlField.focusAndSelect()
            function submit() {
                if (urlField.text.trim() === "") return;
                root.expectEditor = true;
                Roon.muse("liveRadioStationAdd", { url: urlField.text.trim() });
            }
            LineText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant; text: "Enter the URL of any internet radio stream in MP3, AAC, or FLAC format. You can also enter links to TuneIn stations" }
            LoomTextField { id: urlField; width: parent.width; labelText: "URL"; placeholderText: "https://"; onAccepted: urlDlg.submit() }
            LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "content_paste"; text: "Paste from clipboard"; onClicked: { urlField.inputItem.selectAll(); urlField.inputItem.paste(); } }
            // Roon's closable error banner.
            Rectangle {
                visible: !!(root.lr.addError || {}).text
                width: parent.width
                height: visible ? errText.height + Style.spacingM * 2 : 0
                radius: Style.cornerRadiusM
                color: Style.errorContainer
                LineText { id: errText; x: Style.spacingM; y: Style.spacingM; width: parent.width - Style.spacingM * 2 - 40; text: (root.lr.addError || {}).text || ""; color: Style.onErrorContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                LoomIconButton { anchors.right: parent.right; anchors.top: parent.top; buttonSize: 36; iconName: "close"; tooltipText: "Close"; onClicked: Roon.muse("liveRadioAddErrorClear", {}) }
            }
            DLoadingIndicator { visible: !!root.lr.adding; running: visible; anchors.horizontalCenter: parent.horizontalCenter }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: urlDlg.close() },
                LoomButton { variant: "filled"; text: "Add station"; enabled: urlField.text.trim() !== "" && !root.lr.adding; onClicked: urlDlg.submit() }
            ]
        }
    }

    // dialog_edit_channel.
    Lazy {
        id: editor
        LoomDialog {
            id: editor
            property var received: ({})
            property string imageFile: ""
            property bool removeImage: false
            heading: root.se.title || "Edit station"
            dialogWidth: 560
            onClosed: { Roon.muse("liveRadioStationClose", {}); root.pendingKey = ""; }
            function load(s) {
                received = s;
                fName.text = s.name || ""; fDesc.text = s.description || ""; fSite.text = s.website || "";
                fLoc.text = s.location || ""; fFreq.text = s.frequency || ""; fBand.text = s.band || "";
                fLang.text = (s.languages || []).join(", "); fUrl.text = (s.urls || [])[0] || s.url || "";
                imageFile = ""; removeImage = false;
            }
            function save() {
                const a = { key: root.se.key, name: fName.text.trim(), description: fDesc.text.trim(), website: fSite.text.trim(),
                            location: fLoc.text.trim(), frequency: fFreq.text.trim(), band: fBand.text.trim(),
                            languages: fLang.text.split(",").map(x => x.trim()).filter(x => x !== ""),
                            urls: [fUrl.text.trim()].concat((received.urls || []).slice(1)).filter(x => x !== "") };
                if (imageFile !== "") a.image = imageFile;
                if (removeImage) a.removeImage = true;
                Roon.muse("liveRadioStationSave", JSON.parse(JSON.stringify(a)));
            }
            Field { id: fName; label: "Name"; original: editor.received.name || "" }
            Field { id: fDesc; label: "Description"; original: editor.received.description || "" }
            Field { id: fSite; label: "Website"; original: editor.received.website || "" }
            Field { id: fLoc; label: "Broadcast location"; original: editor.received.location || "" }
            Field { id: fFreq; label: "Frequency"; original: editor.received.frequency || "" }
            Field { id: fBand; label: "Band"; original: editor.received.band || "" }
            Field { id: fLang; label: "Languages"; original: (editor.received.languages || []).join(", ") }
            Column {
                width: parent.width
                spacing: 2
                LineText { text: "Stream URL"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                Row {
                    width: parent.width
                    spacing: Style.spacingXS
                    LoomTextField { id: fUrl; width: parent.width - 88 }
                    LoomIconButton { anchors.verticalCenter: parent.verticalCenter; iconName: "content_copy"; tooltipText: "Copy"; onClicked: { clipboard.copy(fUrl.text); root.toast("Copied to clipboard"); } }
                    LoomIconButton { anchors.verticalCenter: parent.verticalCenter; iconName: "check"; tooltipText: "Reset"; visible: fUrl.text !== ((editor.received.urls || [])[0] || editor.received.url || ""); onClicked: fUrl.text = (editor.received.urls || [])[0] || editor.received.url || "" }
                }
            }
            // "Image": the picture, a picker and "Remove image".
            Row {
                width: parent.width
                spacing: Style.spacingM
                CoverArt { width: 72; height: 72; radius: Style.cornerRadiusM; placeholderIcon: "radio"; imageKey: editor.removeImage ? "" : editor.imageFile !== "" ? "file://" + editor.imageFile : (root.se.image || "") }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    LineText { text: "Image"; font.weight: Style.fontWeightMedium }
                    Row {
                        spacing: Style.spacingXS
                        LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Add image"; onClicked: { if (Ui.sandboxed) console.log("loom: file picker (sandboxed)"); else imagePicker.open(); } }
                        LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Remove image"; enabled: !editor.removeImage && (!!root.se.image || editor.imageFile !== ""); onClicked: { editor.imageFile = ""; editor.removeImage = true; } }
                    }
                }
            }
            LineText { visible: !!(root.se.error || {}).text; width: parent.width; text: (root.se.error || {}).text || ""; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: editor.close() },
                LoomButton { variant: "filled"; text: root.se.saveLabel || "Save"; enabled: !root.se.saving; onClicked: editor.save() }
            ]
        }
    }
    ClipboardHelper { id: clipboard }
    FileDialog {
        id: imagePicker
        title: "Image"
        nameFilters: ["Images (*.png *.jpg *.jpeg)"]
        onAccepted: { editor.get().imageFile = String(selectedFile).replace(/^file:\/\//, ""); editor.get().removeImage = false; }
    }
}
