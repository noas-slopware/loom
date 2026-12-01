import QtQuick
import QtQuick.Controls.Basic
import Loom

// Export... of the queue's chosen part (docs: Queue tags and export) or of one item (docs: Item menus, itemExport): what Roon
// would export, each file with the path Roon names it. loomd asks the Core for it and names the files; copying and re-tagging are the client's job,
// and Loom does not do them, so this lists the files and offers the list to copy.
DDialog {
    id: root
    property string scope: "all"
    readonly property var info: Roon.exportInfo || ({})
    readonly property var tracks: info.tracks || []
    signal toast(string text)
    dialogWidth: 640
    heading: "Export"
    onClosed: Roon.clearExportInfo()
    // The item's name when this is one item's Export..., "" for a part of the queue.
    property string itemTitle: ""
    function openFor(s) {
        scope = s;
        itemTitle = "";
        Roon.exportQueue(s);
        open();
    }
    // A selection's Export...: the call is the menu entry's own (itemExport {kind, oids}).
    function openForCall(k, title, call) {
        scope = k;
        itemTitle = title || "";
        if (call) Roon.muse(call.method, call.args || {});
        open();
    }
    function openForItem(k, oid, title) {
        scope = k;
        itemTitle = title || "";
        Roon.muse("itemExport", { kind: k, oid: oid });
        open();
    }
    readonly property string scopeText: itemTitle !== "" || (info.title || "") !== "" ? (info.title || itemTitle)
        : scope === "upcoming" ? "the upcoming items" : scope === "previous" ? "the previously queued items" : "everything in the queue"
    StyledText {
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Theme.onSurfaceVariant
        text: root.info.loading ? "Asking your Roon Core about " + root.scopeText + "…"
            : root.info.failed ? "Export failed to complete."
            : (root.info.count === 1 ? "1 file from " : (root.info.count || 0) + " files from ") + root.scopeText + "."
    }
    StyledText {
        visible: !root.info.loading && !root.info.failed && root.tracks.length > 0
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        font.pixelSize: Ui.fontSizeSmall
        color: Theme.onSurfaceVariant
        text: "Loom lists the files Roon would export. It doesn't copy them."
    }
    Repeater {
        model: root.tracks
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            width: parent.width
            height: 56
            first: index === 0
            last: index === root.tracks.length - 1
            restColor: Theme.surfaceContainerLow
            interactive: false
            Column {
                anchors.left: parent.left
                anchors.right: fmt.left
                anchors.rightMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: row.modelData.title; font.weight: Ui.fontWeightMedium }
                StyledText { width: parent.width; text: row.modelData.outputPath; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; elide: Text.ElideMiddle }
            }
            StyledText { id: fmt; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.format; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        }
    }
    ClipboardHelper { id: clip }
    buttons: [
        DButton { variant: "text"; text: "Done"; onClicked: root.close() },
        DButton {
            variant: "filled"
            iconName: "content_copy"
            text: "Copy list"
            enabled: root.tracks.length > 0
            onClicked: { clip.copy(root.info.manifestCsv || ""); root.toast("Copied to clipboard."); }
        }
    ]
}
