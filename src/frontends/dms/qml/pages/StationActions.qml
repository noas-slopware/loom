import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Loom

// Live Radio station dialogs, Roon's (radiobrowser.broo):
// - dialog_add_or_browse: "Live Radio browser" or "Manually add station";
// - dialog_add_channel "Enter station URL": the URL ("Paste from clipboard"), the Knowledge Base link,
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
        StyledText { id: lab; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        Row {
            width: parent.width
            spacing: Ui.spacingXS
            DTextField { id: tf; width: parent.width - 44 }
            DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: "check"; tooltip: "Reset"; visible: tf.text !== fc.original; onClicked: tf.text = fc.original }
        }
    }
    function openMenu(row, anchor) { Ui.itemMenu("station", row.oid || "", anchor, { context: "stationPage", title: row.title || "", key: row.key || "" }); }
    function edit(key) {
        root.pendingKey = String(key || "");
        root.expectEditor = true;
        Roon.muse("liveRadioStationEdit", { key: root.pendingKey });
        Qt.callLater(() => conn.onLiveRadioChanged());
    }
    function add() { chooser.open(); }
    function addByUrl() { urlField.text = ""; Roon.muse("liveRadioAddErrorClear", {}); urlDlg.open(); }

    // The editor opens when loomd fills stationEdit for the key we asked for, or for a URL that resolved.
    Connections {
        id: conn
        target: Roon
        function onLiveRadioChanged() {
            const s = root.se;
            if (!editor.visible && s.key && root.expectEditor && (s.mode === "create" || s.key === root.pendingKey)) {
                root.expectEditor = false;
                urlDlg.close();
                editor.load(s);
                editor.open();
            }
            if (editor.visible && s.saved) {
                editor.close();
            }
        }
    }

    // dialog_add_or_browse.
    DDialog {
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
                DIcon { id: ci; anchors.verticalCenter: parent.verticalCenter; name: modelData.icon; color: Theme.primary }
                StyledText { anchors.left: ci.right; anchors.leftMargin: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; text: modelData.text; font.pixelSize: Ui.fontSizeLarge }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: chooser.close() } ]
    }

    // dialog_add_channel.
    DDialog {
        id: urlDlg
        heading: "Enter station URL"
        dialogWidth: 520
        onOpened: urlField.focusAndSelect()
        function submit() {
            if (urlField.text.trim() === "") return;
            root.expectEditor = true;
            Roon.muse("liveRadioStationAdd", { url: urlField.text.trim() });
        }
        StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant; text: "Enter the URL of any internet radio stream in MP3, AAC, or FLAC format. You can also enter links to TuneIn stations" }
        DTextField { id: urlField; width: parent.width; label: "URL"; placeholder: "https://"; onAccepted: urlDlg.submit() }
        DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; iconName: "content_paste"; text: "Paste from clipboard"; onClicked: { urlField.inputItem.selectAll(); urlField.inputItem.paste(); } }
        // Roon's closable error banner.
        Rectangle {
            visible: !!(root.lr.addError || {}).text
            width: parent.width
            height: visible ? errText.height + Ui.spacingM * 2 : 0
            radius: Theme.radius("m")
            color: Theme.errorContainer
            StyledText { id: errText; x: Ui.spacingM; y: Ui.spacingM; width: parent.width - Ui.spacingM * 2 - 40; text: (root.lr.addError || {}).text || ""; color: Theme.onErrorContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            DIconButton { anchors.right: parent.right; anchors.top: parent.top; buttonSize: 36; icon: "close"; tooltip: "Close"; onClicked: Roon.muse("liveRadioAddErrorClear", {}) }
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.RichText
            font.family: Theme.fontFamily
            font.pixelSize: Ui.fontSizeMedium
            color: Theme.onSurfaceVariant
            text: "For more information, visit our <a href=\"http://go.roonlabs.com/Roon/kbinternetradio\" style=\"color:" + Theme.primary + "; text-decoration:none;\">Knowledge Base</a>."
            onLinkActivated: link => Ui.openExternal(link)
            HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        BusyIndicator { visible: !!root.lr.adding; running: visible; anchors.horizontalCenter: parent.horizontalCenter }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: urlDlg.close() },
            DButton { variant: "filled"; text: "Add station"; enabled: urlField.text.trim() !== "" && !root.lr.adding; onClicked: urlDlg.submit() }
        ]
    }

    // dialog_edit_channel.
    DDialog {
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
            StyledText { text: "Stream URL"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            Row {
                width: parent.width
                spacing: Ui.spacingXS
                DTextField { id: fUrl; width: parent.width - 88 }
                DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: "content_copy"; tooltip: "Copy"; onClicked: { clip.copy(fUrl.text); root.toast("Copied to clipboard"); } }
                DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: "check"; tooltip: "Reset"; visible: fUrl.text !== ((editor.received.urls || [])[0] || editor.received.url || ""); onClicked: fUrl.text = (editor.received.urls || [])[0] || editor.received.url || "" }
            }
        }
        // "Image": the picture, a picker and "Remove image".
        Row {
            width: parent.width
            spacing: Ui.spacingM
            CoverArt { width: 72; height: 72; radius: Theme.radius("m"); placeholderIcon: "radio"; imageKey: editor.removeImage ? "" : editor.imageFile !== "" ? "file://" + editor.imageFile : (root.se.image || "") }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                StyledText { text: "Image"; font.weight: Ui.fontWeightMedium }
                Row {
                    spacing: Ui.spacingXS
                    DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Add image"; onClicked: { if (Ui.sandboxed) console.log("loom: file picker (sandboxed)"); else imagePicker.open(); } }
                    DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Remove image"; enabled: !editor.removeImage && (!!root.se.image || editor.imageFile !== ""); onClicked: { editor.imageFile = ""; editor.removeImage = true; } }
                }
            }
        }
        StyledText { visible: !!(root.se.error || {}).text; width: parent.width; text: (root.se.error || {}).text || ""; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: editor.close() },
            DButton { variant: "filled"; text: root.se.saveLabel || "Save"; enabled: !root.se.saving; onClicked: editor.save() }
        ]
    }
    ClipboardHelper { id: clip }
    FileDialog {
        id: imagePicker
        title: "Image"
        nameFilters: ["Images (*.png *.jpg *.jpeg)"]
        onAccepted: { editor.imageFile = String(selectedFile).replace(/^file:\/\//, ""); editor.removeImage = false; }
    }
}
