import QtQuick
import Loom

// Roon's dialog_share_link (socialshare.broo): "Share album" / "Share track" / "Share artist" with the item's
// picture and names, "Copy link" and "Email", and Loom's own Mastodon and Bluesky; the link is fetched when it opens. dialog_share_error's two
// states when the Core can't make one (shareLinkOpen.error).
DDialog {
    id: root
    property string kind: "album"
    signal toast(string text)
    property string itemTitle: ""
    property string itemSubtitle: ""
    property string image: ""
    readonly property var link: Roon.shareLink || ({})
    readonly property var linkOpen: Roon.shareLinkOpen || ({})
    property string asked: ""
    readonly property bool mine: link.kind === kind && (asked === "" || String(link.oid || "") === asked || asked === "page")
    readonly property string err: linkOpen.error || ""
    heading: err === "NotAvailableNoServices" ? "Can't Access this Content" : err === "NotAvailablRegion" ? "Not available in your region"
           : kind === "artist" ? "Share artist" : kind === "track" ? "Share track" : "Share album"
    function openFor(k, oid, title, hint) {
        kind = k;
        itemTitle = title || "";
        itemSubtitle = hint && hint.subtitle ? hint.subtitle : "";
        image = hint && hint.image ? hint.image : "";
        asked = oid ? String(oid) : "page";
        Roon.loadShareLink(k, oid || "");
        open();
    }
    readonly property bool ready: mine && !!link.url
    readonly property string postText: (kind === "artist" ? itemTitle : Ui.titleBy(itemTitle, itemSubtitle)) + "\n" + (link.url || "")
    // The header: picture and names.
    Row {
        visible: root.err === "" && (root.itemTitle !== "" || root.image !== "")
        width: parent.width
        spacing: Ui.spacingM
        CoverArt { width: 64; height: 64; imageKey: root.image; visible: root.image !== ""; circle: root.kind === "artist" }
        Column {
            width: parent.width - 64 - Ui.spacingM
            anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: root.itemTitle; font.weight: Ui.fontWeightMedium; font.pixelSize: Ui.fontSizeLarge }   // the dialogs' sans, as every other item line in a dialog
            StyledText { visible: root.itemSubtitle !== ""; width: parent.width; text: root.itemSubtitle; color: Theme.onSurfaceVariant }
        }
    }
    StyledText { visible: root.err === "NotAvailableNoServices"; width: parent.width; text: "You don't have access to this content with your current library/streaming services"; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    StyledText { visible: root.err === "" && root.mine && !!root.link.loading; width: parent.width; text: "Getting the link…"; color: Theme.onSurfaceVariant }
    StyledText { visible: root.err === "" && root.mine && !!root.link.failed; width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Loom couldn't make a link for this."; color: Theme.error }
    ClipboardHelper { id: clip }
    // Where to: two by two, so all four keep their names on a phone too.
    Grid {
        id: ways
        visible: root.err === ""
        width: parent.width
        topPadding: Ui.spacingS
        columns: 2
        spacing: Ui.spacingS
        readonly property real cell: (width - spacing) / 2
        DButton {
            width: ways.cell
            variant: "filled"
            iconName: "content_copy"
            text: "Copy link"
            enabled: root.ready
            onClicked: { clip.copy(root.link.url); root.close(); root.toast("Sharable link created"); }
        }
        DButton {
            width: ways.cell
            variant: "tonal"
            iconName: "mail"
            text: "Email"
            enabled: root.ready
            onClicked: Ui.openWebLink("mailto:?subject=" + encodeURIComponent(root.itemTitle) + "&body=" + encodeURIComponent(root.link.url))
        }
        ShareSites { buttonWidth: ways.cell; enabled: root.ready; onShare: site => Ui.shareText(site, root.postText) }
    }
    buttons: DButton { variant: "text"; text: root.err !== "" ? "OK" : "Done"; onClicked: root.close() }
}
