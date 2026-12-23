import QtQuick
import Loom
import "ArcFmt.js" as Fmt

// What lies over the window only in Loom ARC: the sign-in screens and the question before a download over a metered connection.
Item {
    id: root
    function shot(which) { if (which === "cellular") ask.show("album", "", 734003200); else signIn.shot = which; }
    ArcSignIn { id: signIn }
    Connections {
        target: ArcApi
        function onCellularQuestion(type, id, bytes) { ask.show(type, id, bytes); }
    }
    ConfirmDialog {
        id: ask
        property string type
        property string itemId
        property real bytes: 0
        function show(t, i, b) { type = t; itemId = i; bytes = b; open(); }
        heading: "Download over a metered connection?"
        message: "This " + (type === "playlist" ? "playlist" : "album") + (bytes > 0 ? " uses about " + Fmt.bytes(bytes) + " of your data." : " counts against your data.")
        confirmText: "Download anyway"
        onConfirmed: ArcApi.download(type, itemId, true)
    }
}
