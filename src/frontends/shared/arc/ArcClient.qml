import QtQuick

// arcd's own calls and props (docs/arc-ipc.md, "arcd's own names"), for the parts of the Qt frontends only Loom ARC has. Each
// frontend's ArcApi singleton is this with its own Roon object and its own way to show a message.
// call(method, args): nobody waits, a failure is shown as a message. request(method, args, done): done(ok, result | reason).
QtObject {
    id: api
    required property var roon             // the frontend's Roon singleton
    signal message(string text)            // something to tell the user, in the frontend's own way
    signal openUrl(string url)
    readonly property bool on: roon.arcMode
    readonly property var props: roon.arc
    readonly property var session: props.session || ({})
    readonly property var connection: props.connection || ({})
    readonly property var constants: props.constants || ({})
    readonly property var cores: props.cores || []
    readonly property string loginUrl: props.loginUrl || ""
    readonly property var player: props.player || ({})
    readonly property var offline: props.offline || ({})
    readonly property var downloads: props.downloads || ({})
    readonly property var counts: downloads.counts || ({})
    readonly property var smart: downloads.smart || ({})
    readonly property var muse: props.muse || ({})
    // Whether any block of MUSE changes the sound.
    readonly property bool museOn: {
        const s = muse.settings || {};
        return ["parametric_eq", "headphone_eq", "crossfeed", "volume_leveling", "balance"].some(k => !!s[k] && !!s[k].is_enabled);
    }
    readonly property var outputs: props.outputs || ({})
    readonly property var browse: props.browseSettings || ({})
    readonly property var continueListening: props.continueListening && props.continueListening.trackIds ? props.continueListening : null

    property var waiting: ({})
    function request(method, args, done) {
        const id = roon.request("arc:" + method, args || ({}));
        if (done)
            waiting[id] = done;
        return id;
    }
    function call(method, args) {
        request(method, args, (ok, r) => { if (!ok) api.say(String(r)); });
    }
    function say(text) {
        if (text)
            message(text);
    }
    readonly property Connections replies: Connections {
        target: api.roon
        function onReplied(id, ok, value) {
            const done = api.waiting[id];
            delete api.waiting[id];
            if (done)
                done(ok, value);
        }
    }

    // The browser opens the sign-in page: arcd does it itself, unless it is set not to.
    function login() {
        request("login", {}, (ok, r) => {
            if (!ok)
                api.say(String(r));
            else if (r.url && !r.opensBrowser)
                api.openUrl(r.url);
        });
    }

    // ---- downloads
    // The download row of an album or playlist, or null. (`downloads` changes with every row, the model's rows in place.)
    function downloadOf(type, id) {
        downloads;
        const m = roon.arcDownloads;
        for (let i = 0; i < m.count; ++i) {
            const r = m.get(i);
            if (r.objectType === type && r.objectId === id)
                return r;
        }
        return null;
    }
    // On a metered connection with "Download on Wi-Fi only" arcd asks first (the window's dialog, then again with force).
    signal cellularQuestion(string type, string id, real bytes)
    function download(type, id, force) {
        request("download", { objectType: type, objectId: id, force: !!force }, (ok, r) => {
            if (!ok)
                api.say(String(r));
            else if (r.needsConfirmation)
                api.cellularQuestion(type, id, Number(r.estimatedBytes) || 0);
            else
                api.say("Added to your downloads.");
        });
    }
    function removeDownload(type, id) {
        request("removeDownload", { objectType: type, objectId: id }, (ok, r) => api.say(ok ? "Removed from your downloads." : String(r)));
    }

    // ---- MUSE
    function setMuse(block, values) {
        const patch = {};
        patch[block] = values;
        call("setDspSettings", { settings: patch });
    }
}
