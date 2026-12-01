import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's message hero (component_message_hero, messages.broo:70-110): a dimmed window with a centred card for the first
// Core message that has a `hero` template: the title, the body, the action link (actionLabel: opens actionUrl, then
// messageEngaged and the hero goes) and a close X (messageDismiss). Marked seen (messageSeen) when it shows.
Kirigami.PromptDialog {
    id: dlg
    property var window: null
    readonly property var msg: Roon.coreMessages.hero || ({})
    readonly property var h: msg.hero || msg
    readonly property bool has: !!msg.oid && (!!h.title || !!h.body)
    readonly property Item overlayItem: Controls.Overlay.overlay
    property string seenOid: ""
    parent: overlayItem
    title: h.title || ""
    subtitle: h.body || ""
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.NoButton
    showCloseButton: true
    closePolicy: Controls.Popup.CloseOnEscape
    customFooterActions: [
        Kirigami.Action {
            text: dlg.h.actionLabel || ""
            icon.name: "internet-services"
            visible: !!dlg.h.actionLabel
            onTriggered: {
                const oid = dlg.msg.oid;
                if (dlg.h.actionUrl)
                    Qt.openUrlExternally(dlg.h.actionUrl);
                Roon.muse("messageEngaged", { oid: oid });
                Roon.muse("messageDismiss", { oid: oid });
                dlg.close();
            }
        }
    ]
    // Opened once the window has its size.
    readonly property bool ready: has && !!overlayItem && overlayItem.width > 0 && overlayItem.height > 0
    onReadyChanged: if (ready) Qt.callLater(open); else if (!has) close()
    onAboutToShow: if (msg.oid && seenOid !== String(msg.oid)) { seenOid = String(msg.oid); Roon.muse("messageSeen", { oid: msg.oid }); }
    // The X: Roon dismisses the message for good.
    onRejected: if (msg.oid) Roon.muse("messageDismiss", { oid: msg.oid })
}
