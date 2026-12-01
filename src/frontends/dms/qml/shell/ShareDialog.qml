import QtQuick
import Loom

// The "Share" entry of an album, track or artist menu (docs: Share link): Roon's sharable link, to copy.
DDialog {
    id: root
    property string kind: "album"
    signal toast(string text)
    property string itemTitle: ""
    readonly property var link: Roon.shareLink || ({})
    // The link prop belongs to this dialog's item only while its kind and oid match what was asked.
    property string asked: ""
    readonly property bool mine: link.kind === kind && (asked === "" || String(link.oid || "") === asked || asked === "page")
    heading: "Get sharable link"
    function openFor(k, oid, title) {
        kind = k;
        itemTitle = title || "";
        asked = oid ? String(oid) : "page";
        Roon.loadShareLink(k, oid || "");
        open();
    }
    StyledText {
        visible: root.itemTitle !== ""
        width: parent.width
        text: root.itemTitle
        font.weight: Ui.fontWeightMedium
        font.pixelSize: Ui.fontSizeLarge
    }
    StyledText {
        visible: root.mine && !!root.link.loading
        width: parent.width
        text: "Getting the link…"
        color: Theme.onSurfaceVariant
    }
    StyledText {
        visible: root.mine && !!root.link.failed
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        text: "Roon couldn't make a link for this."
        color: Theme.error
    }
    Rectangle {
        visible: root.mine && !!root.link.url
        width: parent.width
        height: 56
        radius: Theme.radius("xs")
        color: Theme.surfaceContainerHighest
        TextInput {
            id: urlField
            anchors.fill: parent
            anchors.leftMargin: Ui.spacingL
            anchors.rightMargin: Ui.spacingL
            verticalAlignment: TextInput.AlignVCenter
            readOnly: true
            selectByMouse: true
            font.family: Theme.fontFamily
            font.pixelSize: Ui.fontSizeMedium
            color: Theme.onSurface
            clip: true
            text: root.mine ? (root.link.url || "") : ""
            Accessible.name: "Link"
        }
    }
    ClipboardHelper { id: clip }
    buttons: [
        DButton { variant: "text"; text: "Done"; onClicked: root.close() },
        DButton {
            variant: "filled"
            iconName: "content_copy"
            text: "Copy link"
            enabled: root.mine && !!root.link.url
            onClicked: { clip.copy(root.link.url); root.close(); root.toast("Sharable link created"); }
        }
    ]
}
