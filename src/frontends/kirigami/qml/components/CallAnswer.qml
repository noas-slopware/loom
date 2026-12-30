import QtQuick
import LoomKirigami

// The answer to one call: callResult keeps the last one, so expect() notes its seq before the call goes out and got() fires for a
// newer one with that name. forget() when the asker is gone.
QtObject {
    id: root
    property string call
    property bool waiting: false
    property int since: 0
    signal got(bool ok, string text)
    function expect() { since = Number((Roon.callResult || {}).seq) || 0; waiting = true; }
    function forget() { waiting = false; }

    property Connections link: Connections {
        target: Roon
        enabled: root.waiting
        function onCallResultChanged() {
            const r = Roon.callResult || ({});
            if (r.call !== root.call || (Number(r.seq) || 0) <= root.since)
                return;
            root.waiting = false;
            root.got(!!r.ok, r.text || (r.ok ? "" : "There was an Unexpected error: " + (r.status || "")));
        }
    }
}
