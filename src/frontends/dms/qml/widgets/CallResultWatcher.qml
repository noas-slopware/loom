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
    function arm() {
        since = Roon.callResult.seq > 0 ? Roon.callResult.seq : 0;
        armed = true;
    }
    function disarm() { armed = false; }
    Connections {
        target: Roon
        function onCallResultChanged() {
            const r = Roon.callResult;
            if (!root.armed || r.call !== root.call || !(r.seq > root.since))
                return;
            root.armed = false;
            root.got(r.ok === true, r.text ? String(r.text) : "");
        }
    }
}
