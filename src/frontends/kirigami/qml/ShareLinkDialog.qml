import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's link sharing (dialog_share_link, popup_share_link): Roon.shareLink = { kind, oid, loading, url, failed }
// (Sharing::GetShareLink, prefetched when the menu entry is chosen). A wide window gets Roon's dialog: header "Share
// artist" / "Share album" / "Share track" with the item's cover and names, and the buttons "Copy link" and "Email".
// A phone-width window gets the popup variant as a bottom sheet: title "Share to" (with its quotes) and the items
// "Copy Link" and "Email". Email hands a mailto: URL to the system. Loom adds Mastodon and Bluesky to both.
SheetDialog {
    id: dlg
    readonly property var sl: Roon.shareLink || ({})
    readonly property string kind: String(sl.kind || "")
    readonly property bool popupStyle: sheet
    // The item's cover and names {title, subtitle, image, round}: the header of the menu it was chosen from, or what the open
    // page says about it (the top bar's Share button).
    property var hdr: ({})
    function openFor(header) { hdr = header || ({}); open(); }
    readonly property string headline: kind === "artist" ? "Share artist" : kind === "album" ? "Share album" : kind === "track" ? "Share track" : "Share"
    readonly property bool ready: !!sl.url

    function copyLink() {
        if (!ready)
            return;
        clip.text = sl.url;
        clip.selectAll();
        clip.copy();
        if (Router.window)
            Router.window.showPassiveNotification("Link copied.");
        dlg.close();
    }
    function email() {
        if (!ready)
            return;
        // Roon's own mail (socialshare.broo: `mailto:?subject=Listen to what I found in Roon&body=Check this out in Roon: ` + link).
        Qt.openUrlExternally("mailto:?subject=" + encodeURIComponent("Listen to what I found in Loom") + "&body=" + encodeURIComponent("Check this out in Loom: " + sl.url));
        dlg.close();
    }
    function post(service) {
        if (!ready)
            return;
        const t = String(hdr.title || ""), a = kind === "artist" ? "" : String(hdr.subtitle || "");
        Router.postLink(service, (t ? t + (a ? " by " + a : "") + "\n" : "") + sl.url);
        dlg.close();
    }

    title: popupStyle ? "\"Share to\"" : headline
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [
        Kirigami.Action { text: "Close"; icon.name: "dialog-close"; visible: !dlg.popupStyle; onTriggered: dlg.close() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        TextEdit { id: clip; visible: false }

        // Roon's dialog: cover and names on top.
        RowLayout {
            visible: !dlg.popupStyle && (!!dlg.hdr.title || !!dlg.hdr.image)
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                Layout.preferredHeight: Kirigami.Units.gridUnit * 5
                imageKey: dlg.hdr.image || ""
                round: !!dlg.hdr.round
                fallbackIcon: dlg.kind === "artist" ? "user" : "media-optical-audio"
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Heading { Layout.fillWidth: true; level: 3; text: dlg.hdr.title || ""; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight }
                Controls.Label { Layout.fillWidth: true; visible: !!dlg.hdr.subtitle; text: dlg.hdr.subtitle || ""; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; color: Kirigami.Theme.disabledTextColor }
            }
        }

        Controls.BusyIndicator { visible: !!dlg.sl.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
        Controls.Label {
            Layout.fillWidth: true
            visible: !dlg.sl.loading && !dlg.ready
            wrapMode: Text.Wrap
            text: dlg.sl.failed ? "Roon couldn't make a link for this." : ""
            color: Kirigami.Theme.negativeTextColor
        }
        Kirigami.SelectableLabel {
            Layout.fillWidth: true
            visible: !dlg.popupStyle && dlg.ready
            text: dlg.sl.url || ""
            wrapMode: Text.WrapAnywhere
        }

        // The dialog's two buttons (tooltips are Roon's share_link.copy_link and share_link.email).
        RowLayout {
            visible: !dlg.popupStyle
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Button {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: "Copy link"
                icon.name: "edit-copy"
                enabled: dlg.ready
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Copy link"
                onClicked: dlg.copyLink()
            }
            Controls.Button {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: "Email"
                icon.name: "mail-send"
                enabled: dlg.ready
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Email"
                onClicked: dlg.email()
            }
        }
        ShareSites {
            visible: !dlg.popupStyle
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing - parent.spacing
            enabled: dlg.ready
            onChosen: service => dlg.post(service)
        }

        // The popup variant (popup_share_link): "Copy Link", "Email".
        ColumnLayout {
            visible: dlg.popupStyle
            Layout.fillWidth: true
            spacing: 0
            Controls.ItemDelegate {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(implicitHeight, Kirigami.Units.gridUnit * 2.75)
                text: "Copy Link"
                icon.name: "edit-copy"
                enabled: dlg.ready
                onClicked: dlg.copyLink()
            }
            Controls.ItemDelegate {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(implicitHeight, Kirigami.Units.gridUnit * 2.75)
                text: "Email"
                icon.name: "mail-send"
                enabled: dlg.ready
                onClicked: dlg.email()
            }
            ShareSites {
                rows: true
                Layout.fillWidth: true
                enabled: dlg.ready
                onChosen: service => dlg.post(service)
            }
        }
    }
}
