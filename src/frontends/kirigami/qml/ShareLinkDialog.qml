import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The menus' "Share…": Roon's sharable link for an album, track or artist (Roon.shareLink = { kind, oid,
// loading, url, failed }), with Copy. Roon's image share cards and the Imgur upload are not offered.
Kirigami.Dialog {
    id: dlg
    readonly property var sl: Roon.shareLink || ({})
    title: "Share"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Copy link"
            icon.name: "edit-copy"
            enabled: !!dlg.sl.url
            onTriggered: { clip.text = dlg.sl.url; clip.selectAll(); clip.copy(); root.showPassiveNotification("Link copied."); dlg.close(); }
        },
        Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: dlg.close() }
    ]
    ColumnLayout {
        TextEdit { id: clip; visible: false }
        spacing: Kirigami.Units.largeSpacing
        Controls.BusyIndicator { visible: !!dlg.sl.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
        Controls.Label {
            Layout.fillWidth: true
            visible: !dlg.sl.loading && !dlg.sl.url
            wrapMode: Text.Wrap
            text: dlg.sl.failed ? "Roon couldn't make a link for this." : ""
            color: Kirigami.Theme.negativeTextColor
        }
        Kirigami.SelectableLabel {
            Layout.fillWidth: true
            visible: !!dlg.sl.url
            text: dlg.sl.url || ""
            wrapMode: Text.WrapAnywhere
        }
    }
}
