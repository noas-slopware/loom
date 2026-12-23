import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ArcFmt.js" as Fmt

// What lies over the window only in Loom ARC: the sign-in screens and the question before a download over a metered connection.
Item {
    id: root
    property var window: null
    function shot(step) { signIn.shot = step; }
    function shotCellular() { ask.show("album", "", 734003200); }
    ArcSignIn { id: signIn; window: root.window }
    Connections {
        target: ArcApi
        function onCellularQuestion(type, id, bytes) { ask.show(type, id, bytes); }
    }
    Kirigami.PromptDialog {
        id: ask
        property string type
        property string itemId
        property real bytes: 0
        function show(t, i, b) { type = t; itemId = i; bytes = b; open(); }
        parent: Controls.Overlay.overlay
        title: "Download over a metered connection?"
        subtitle: bytes > 0 ? "This " + (type === "playlist" ? "playlist" : "album") + " uses about " + Fmt.bytes(bytes) + " of your data."
                            : "This " + (type === "playlist" ? "playlist" : "album") + " counts against your data."
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action { text: "Download anyway"; icon.name: "folder-download"; onTriggered: { ask.close(); ArcApi.download(ask.type, ask.itemId, true); } }
        ]
    }
}
