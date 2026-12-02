import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Add an image" (dialog_edit_image): "Drag in an image", "or", "Browse for image", "or", "Paste URL from clipboard".
// chosen({path}) for a file on this machine, chosen({data}) for the bytes of a URL (base64): the editor saves them as
// mainImage {pref: "edit", upload}. loomd checks Roon's limits again ("This image is too large", valid JPG or PNG).
SheetDialog {
    id: root
    property string error: ""
    property bool warn: false
    signal chosen(var upload)
    readonly property int maxBytes: 15728640

    function openFor() {
        error = "";
        warn = false;
        open();
    }
    function isImagePath(p) { return /\.(jpe?g|png)$/i.test(String(p)); }
    function takeFile(url, failure) {
        const u = String(url || "");
        const path = decodeURIComponent(u.replace(/^file:\/\//, ""));
        if (path === "" || u === "") {
            error = failure;
            warn = false;
            return;
        }
        if (!isImagePath(path)) {
            error = "The following files did not get added. Are they valid JPG or PNG files?";
            warn = true;
            return;
        }
        close();
        chosen({ path: path });
    }
    // Base64 of the raw bytes, done here: Qt.btoa takes a string and writes it as UTF-8, so every byte above 127 came out as two,
    // and String.fromCharCode.apply on a typed array's subarray gave zeros in QML's engine.
    function bytesToBase64(buf) {
        const a = new Uint8Array(buf);
        const abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const out = [];
        for (let i = 0; i < a.length; i += 3) {
            const n = (a[i] << 16) | ((i + 1 < a.length ? a[i + 1] : 0) << 8) | (i + 2 < a.length ? a[i + 2] : 0);
            out.push(abc[(n >> 18) & 63] + abc[(n >> 12) & 63] + (i + 1 < a.length ? abc[(n >> 6) & 63] : "=") + (i + 2 < a.length ? abc[n & 63] : "="));
        }
        return out.join("");
    }
    // "Paste URL from clipboard": a file path or file:// URL is used as a file; http(s) is fetched here.
    // `shotText` stands in for the clipboard in the screenshot / call-check hooks.
    function pasteUrl(shotText) {
        let t = "";
        if (shotText) {
            t = String(shotText).trim();
        } else {
            clip.text = "";
            clip.paste();
            t = clip.text.trim();
        }
        if (t === "") {
            error = "Failed to load image from clipboard";
            warn = false;
            return;
        }
        if (/^(file:\/\/|\/)/.test(t)) {
            takeFile(t, "Failed to load image from clipboard");
            return;
        }
        if (!/^https?:\/\//i.test(t)) {
            error = "Failed to load image from clipboard";
            warn = false;
            return;
        }
        const xhr = new XMLHttpRequest();
        xhr.responseType = "arraybuffer";
        xhr.onreadystatechange = function () {
            if (xhr.readyState !== XMLHttpRequest.DONE)
                return;
            if (xhr.status < 200 || xhr.status >= 300 || !xhr.response) {
                root.error = "There was an Unexpected error: " + (xhr.status || "no answer");
                root.warn = false;
                return;
            }
            if (xhr.response.byteLength > root.maxBytes) {
                root.error = "This image is too large";
                root.warn = false;
                return;
            }
            root.close();
            root.chosen({ data: root.bytesToBase64(xhr.response) });
        };
        xhr.open("GET", t);
        xhr.send();
    }

    title: "Add an image"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        TextEdit { id: clip; visible: false }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 6
            radius: Kirigami.Units.cornerRadius
            color: drop.containsDrag ? Qt.alpha(Kirigami.Theme.highlightColor, 0.15) : "transparent"
            border.width: 2
            border.color: drop.containsDrag ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
            Controls.Label {
                anchors.centerIn: parent
                text: "Drag in an image"
                color: Kirigami.Theme.disabledTextColor
            }
            DropArea {
                id: drop
                anchors.fill: parent
                onDropped: dropEvent => root.takeFile(dropEvent.hasUrls ? dropEvent.urls[0] : "", "Failed to load image from drag/drop")
            }
        }
        Controls.Label { Layout.alignment: Qt.AlignHCenter; text: "or"; color: Kirigami.Theme.disabledTextColor }
        Controls.Button {
            Layout.alignment: Qt.AlignHCenter
            icon.name: "document-open"
            text: "Browse for image"
            onClicked: browse.open()
        }
        Controls.Label { Layout.alignment: Qt.AlignHCenter; text: "or"; color: Kirigami.Theme.disabledTextColor }
        Controls.Button {
            Layout.alignment: Qt.AlignHCenter
            icon.name: "edit-paste"
            text: "Paste URL from clipboard"
            onClicked: root.pasteUrl()
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.error !== ""
            text: (root.warn ? "Warning\n" : "") + root.error
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            color: Kirigami.Theme.negativeTextColor
        }
    }

    FileDialog {
        id: browse
        title: "Add an image"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Images (*.jpg *.jpeg *.png)"]
        onAccepted: root.takeFile(selectedFile, "Failed to load image from file browser")
    }
}
