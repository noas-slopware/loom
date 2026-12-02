import QtQuick
import Loom

// Waits for the loomd `callResult` prop of one call (Roon's error banners, docs: "Error banners"): arm() remembers the
// sequence number, then the first newer result for `call` fires got(ok, text).
Item {
    id: root
    property string call: ""
    property int since: 0
    property bool armed: false
    signal got(bool ok, string text)
    // Roon's win_spinner text while the Core works on this call ("" = no busy window).
    property string busyText: ({ createPlaylistFolder: "Creating...", createSmartPlaylist: "Creating...", renamePlaylistFolder: "Renaming...",
                                 storageAdd: "Adding...", storageAddShare: "Adding...", storageEdit: "Saving..." })[call] || ""
    function arm() {
        since = Roon.callResult.seq > 0 ? Roon.callResult.seq : 0;
        armed = true;
        if (busyText !== "") Ui.busy(busyText);
    }
    function disarm() { armed = false; if (busyText !== "") Ui.busyDone(); }
    Connections {
        target: Roon
        function onCallResultChanged() {
            const r = Roon.callResult;
            if (!root.armed || r.call !== root.call || !(r.seq > root.since))
                return;
            root.armed = false;
            if (root.busyText !== "") Ui.busyDone();
            root.got(r.ok === true, r.text ? String(r.text) : "");
        }
    }
}
