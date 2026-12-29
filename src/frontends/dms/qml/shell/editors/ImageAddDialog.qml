import QtQuick
import QtQuick.Dialogs
import Loom
import qs.DCommon.Common

// Roon's dialog_edit_image "Add an image": "Drag in an image", "or", "Browse for image", "or", "Paste URL from clipboard".
// chosen({path}) for a file (loomd reads it and checks Roon's limits), chosen({data}) for an image fetched from a URL.
LoomDialog {
    id: root
    property string error: ""
    signal chosen(var upload)
    heading: "Add an image"
    dialogWidth: 460
    onAboutToShow: error = ""
    readonly property var exts: ["jpg", "jpeg", "png"]
    function localPath(url) { let p = url.toString(); if (p.startsWith("file://")) p = decodeURIComponent(p.substring(7)); return p; }
    function take(path, failText) {
        if (path === "") { error = failText; return; }
        if (exts.indexOf(String(path).split(".").pop().toLowerCase()) < 0) { bad.get().open(); return; }
        close();
        chosen({ path: path });
    }
    function b64(b) {
        const t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const out = [];
        for (let i = 0; i < b.length; i += 3) {
            const n = (b[i] << 16) | ((i + 1 < b.length ? b[i + 1] : 0) << 8) | (i + 2 < b.length ? b[i + 2] : 0);
            out.push(t[(n >> 18) & 63] + t[(n >> 12) & 63] + (i + 1 < b.length ? t[(n >> 6) & 63] : "=") + (i + 2 < b.length ? t[n & 63] : "="));
        }
        return out.join("");
    }
    // An image URL from the clipboard is fetched here and sent as base64.
    function fromUrl(u) {
        u = String(u || "").trim();
        if (!/^https?:\/\//.test(u)) { error = "Failed to load image from clipboard"; return; }
        if (Ui.sandboxed) { console.warn("loom: would fetch " + u); error = "Failed to load image from clipboard"; return; }
        const x = new XMLHttpRequest();
        x.responseType = "arraybuffer";
        x.onreadystatechange = () => {
            if (x.readyState !== XMLHttpRequest.DONE) return;
            if (x.status !== 200 || !x.response) { error = "Failed to load image from clipboard"; return; }
            const b = new Uint8Array(x.response);
            if (b.length > 15728640) { error = "This image is too large"; return; }
            close();
            chosen({ data: b64(b) });
        };
        x.open("GET", u);
        x.send();
    }
    Rectangle {
        width: parent.width
        height: 120
        radius: Style.cornerRadiusL
        color: drop.containsDrag ? Style.secondaryContainer : Style.hostChipSurface
        border.width: 1
        border.color: Style.outlineVariant
        LineText { anchors.centerIn: parent; text: "Drag in an image"; color: Style.onSurfaceVariant }
        DropArea {
            id: drop
            anchors.fill: parent
            onDropped: d => { if (d.hasUrls && d.urls.length) root.take(root.localPath(d.urls[0]), "Failed to load image from drag/drop"); else root.error = "Failed to load image from drag/drop"; }
        }
    }
    LineText { anchors.horizontalCenter: parent.horizontalCenter; text: "or"; color: Style.onSurfaceVariant }
    LoomButton { anchors.horizontalCenter: parent.horizontalCenter; variant: "tonal"; iconName: "folder_open"; text: "Browse for image"; onClicked: files.open() }
    LineText { anchors.horizontalCenter: parent.horizontalCenter; text: "or"; color: Style.onSurfaceVariant }
    LoomButton { anchors.horizontalCenter: parent.horizontalCenter; variant: "tonal"; iconName: "content_paste"; text: "Paste URL from clipboard"; onClicked: { paste.text = ""; paste.paste(); root.fromUrl(paste.text); } }
    TextEdit { id: paste; visible: false }
    LineText { visible: root.error !== ""; width: parent.width; text: root.error; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() } ]
    FileDialog {
        id: files
        title: "Add an image"
        nameFilters: ["Images (*.jpg *.jpeg *.png)"]
        onAccepted: root.take(root.localPath(selectedFile), "Failed to load image from file browser")
    }
    Lazy {
        id: bad
        LoomDialog {
            id: bad
            heading: "Warning"
            LineText { width: parent.width; text: "The following files did not get added. Are they valid JPG or PNG files?"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "text"; text: "OK"; onClicked: bad.close() } ]
        }
    }
}
