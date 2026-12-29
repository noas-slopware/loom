import QtQuick
import Loom
import qs.DCommon.Common

// Roon's dialog_share_link (socialshare.broo): "Share album" / "Share track" / "Share artist" with the item's
// picture and names, "Copy link" and "Email", and Loom's own Mastodon and Bluesky; the link is fetched when it opens. A link that can't be
// opened is ShellA's shareError.
LoomDialog {
    id: root
    property string kind: "album"
    signal toast(string text)
    property string itemTitle: ""
    property string itemSubtitle: ""
    property string image: ""
    readonly property var link: Roon.shareLink || ({})
    property string asked: ""
    readonly property bool mine: link.kind === kind && (asked === "" || String(link.oid || "") === asked || asked === "page")
    heading: kind === "artist" ? "Share artist" : kind === "track" ? "Share track" : "Share album"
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
        visible: (root.itemTitle !== "" || root.image !== "")
        width: parent.width
        spacing: Style.spacingM
        CoverArt { width: 64; height: 64; imageKey: root.image; visible: root.image !== ""; circle: root.kind === "artist" }
        Column {
            width: parent.width - 64 - Style.spacingM
            anchors.verticalCenter: parent.verticalCenter
            LineText { width: parent.width; text: root.itemTitle; font.weight: Style.fontWeightMedium; font.pixelSize: Style.fontSizeLarge }   // the dialogs' sans, as every other item line in a dialog
            LineText { visible: root.itemSubtitle !== ""; width: parent.width; text: root.itemSubtitle; color: Style.onSurfaceVariant }
        }
    }
    LineText { visible: root.mine && !!root.link.loading; width: parent.width; text: "Getting the link…"; color: Style.onSurfaceVariant }
    LineText { visible: root.mine && !!root.link.failed; width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Loom couldn't make a link for this."; color: Style.error }
    ClipboardHelper { id: clip }
    // Where to: two by two, so all four keep their names on a phone too.
    Grid {
        id: ways
        width: parent.width
        topPadding: Style.spacingS
        columns: 2
        spacing: Style.spacingS
        readonly property real cell: (width - spacing) / 2
        LoomButton {
            width: ways.cell
            variant: "filled"
            iconName: "content_copy"
            text: "Copy link"
            enabled: root.ready
            onClicked: { clip.copy(root.link.url); root.close(); root.toast("Sharable link created"); }
        }
        LoomButton {
            width: ways.cell
            variant: "tonal"
            iconName: "mail"
            text: "Email"
            enabled: root.ready
            onClicked: Ui.openWebLink("mailto:?subject=" + encodeURIComponent(root.itemTitle) + "&body=" + encodeURIComponent(root.link.url))
        }
        ShareSites { buttonWidth: ways.cell; enabled: root.ready; onShare: site => Ui.shareText(site, root.postText) }
    }
    buttons: LoomButton { variant: "text"; text: "Done"; onClicked: root.close() }
}
