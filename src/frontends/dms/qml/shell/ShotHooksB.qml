import QtQuick
import Loom

// Screenshot hooks for the parity round's group B surfaces (zones, now playing, queue, detail
// pages): `--screenshot b-<name>:<png>`. Main hands every "b-" page name to run().
QtObject {
    id: root
    property var win
    property var player
    property string pending: ""
    property Timer later: Timer { interval: 1600; onTriggered: root.step() }
    function run(name) {
        const p = player;
        switch (name) {
        case "zonepicker": p.openZones(); break;
        case "group": case "transfer": case "zonemenu": case "osd": case "toast": case "nag": p.hookB(name); break;
        case "why": p.hookB("group"); pending = "why"; later.start(); break;
        case "zoneinfo": p.hookB("group"); pending = "zoneinfo"; later.start(); break;
        case "device": case "limits": case "choose": case "info": case "picker": p.zoneHook(name === "device" ? "device" : name); break;
        case "devadv": p.zoneHook("device"); pending = "advanced"; later.start(); break;
        case "audio": win.navigate("settings", { tab: "audio" }); break;
        case "audioall": win.navigate("settings", { tab: "audio" }); pending = "audioall"; later.start(); break;
        default:
            // np-<Page>: Now Playing on that page (Review, Bio, Credits, Lyrics, Disc, Clean, Composition).
            if (name.startsWith("np-")) { win.npPage = name.substring(3); win.showPage("nowplaying"); break; }
            console.warn("no b- hook", name);
        }
    }
    function step() {
        if (pending === "why" || pending === "zoneinfo") player.groupHook(pending);
        else if (pending === "advanced") player.zoneHook("advanced");
        else if (pending === "audioall") { const s = win.findObj(win.contentItem, "audioSettings"); if (s) s.showAll(); }
        pending = "";
    }
}
