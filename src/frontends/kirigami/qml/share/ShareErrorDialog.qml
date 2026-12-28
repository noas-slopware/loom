import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's dialog_share_error (socialshare.broo:163): a Roon share link that opens something this profile can't have.
// Roon.shareLinkOpen.error.state is NotAvailableNoServices ("Can't Access this Content" / "You don't have access to this
// content with your current library/streaming services") or NotAvailablRegion (Roon's spelling: "Not available in
// your region"). It opens by itself when a link's answer carries one of the two.
SheetDialog {
    id: dlg
    readonly property var link: Roon.shareLinkOpen || ({})
    readonly property string error: String((link.error || {}).state || "")
    readonly property bool region: error === "NotAvailablRegion"
    property string shownFor: ""

    function openIfError() {
        // The notification can come before the bindings below are re-evaluated: read the prop itself.
        const l = Roon.shareLinkOpen;
        const err = String((l.error || {}).state || "");
        if (!err || l.loading)
            return;
        const mark = String(l.url || "") + "|" + err;
        if (mark === shownFor)
            return;
        shownFor = mark;
        open();
    }
    Component.onCompleted: openIfError()
    onLinkChanged: openIfError()

    title: region ? "Not available in your region" : "Can't Access this Content"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Ok

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.Icon {
            Layout.alignment: Qt.AlignHCenter
            source: dlg.region ? "globe" : "lock"
            Layout.preferredWidth: Kirigami.Units.iconSizes.huge
            Layout.preferredHeight: Kirigami.Units.iconSizes.huge
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !dlg.region
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            text: "You don't have access to this content with your current library/streaming services"
        }
    }
}
