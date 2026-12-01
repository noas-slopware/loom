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
        case "mix": win.openMix("5001"); break;
        case "playlist": win.openPlaylist("1003"); break;
        case "entry": win.openArtistAt(String(Roon.artist.key || ""), { tab: "discography", recordings: true, focus: [{ column: "composers", id: "26012", text: "をとは", exclude: false }] }); break;
        case "highlight": { const t = Array.prototype.slice.call(Roon.album.tracks || [])[2] || {}; win.openAlbumAt(String(Roon.album.key || ""), [String(t.oid || "")]); break; }
        case "pinned": win.navigate("artist", { key: String(Roon.artist.key || "") }); pending = "pinned"; later.start(); break;
        case "fpicker": win.navigate("artist", { key: String(Roon.artist.key || "") }); pending = "fpicker"; later.start(); break;
        case "viewall": win.navigate("viewall", { title: "All Main albums", rows: (Roon.artist.discography || []).reduce((a, g) => a.concat(Array.prototype.slice.call(g.albums || []).map(x => Object.assign({ kind: "album" }, x))), []).concat(Array.prototype.slice.call(Roon.artist.similar || []).map(x => Object.assign({ kind: "artist" }, x))) }); break;
        case "improver": win.openPlaylist("1003"); pending = "improver"; later.start(); break;
        case "deck": win.navigate("artist", { key: String(Roon.artist.key || "") }); pending = "deck"; later.start(); break;
        case "credits":
            Roon.setTrackSheet({ kind: "credits", title: "拝啓、おとなりさんへ", albumTitle: Roon.album.title || "", albumKey: Roon.album.key || "",
                                 mainPerformers: [{ key: "1", name: "ちょこ" }],
                                 credits: [{ key: "1", name: "ちょこ", role: "Main Performer", section: "Composers and performers" }, { key: "2", name: "MEA", role: "Composer", section: "Composers and performers" },
                                           { key: "3", name: "Mastering Studio", role: "Mastering Engineer", section: "Production" }],
                                 releaseInformation: [{ role: "Label", name: "Toy's Factory", label: "Toy's Factory" }, { role: "Country", name: "JP" }] });
            break;
        case "lyricsheet": Roon.setTrackSheet({ kind: "lyrics", title: "拝啓、おとなりさんへ", text: "Lyrics line one\nLyrics line two", byline: "- MEA (Toy's Factory)", licensedBy: "Lyrics Licensed & Provided by LyricFind", licenseUrl: "http://www.lyricfind.com" }); break;
        case "tag": win.navigate("tag", { id: String(Roon.tagInfo.id || "3301") }); break;
        case "artist": win.navigate("artist", { key: String(Roon.artist.key || "") }); break;
        case "artistdisco": win.navigate("artist", { key: String(Roon.artist.key || "") }); pending = "disco"; later.start(); break;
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
        else if (pending === "deck") { const d = win.findObj(win.contentItem, "artistPage"); if (d) d.openDeckHook(); }
        else if (pending === "improver") { const pl = win.findObj(win.contentItem, "playlistPage"); if (pl) pl.openImproverHook(); }
        else if (pending === "pinned") { const a = win.findObj(win.contentItem, "artistPage"); if (a) a.contentY = 900; }
        else if (pending === "fpicker") { const a = win.findObj(win.contentItem, "artistPage"); if (a) { a.tab = "discography"; a.openFocusPickerHook(); } }
        else if (pending === "disco") { const p = win.findObj(win.contentItem, "artistPage"); if (p) p.tab = "discography"; }
        else if (pending === "audioall") { const s = win.findObj(win.contentItem, "audioSettings"); if (s) s.showAll(); }
        pending = "";
    }
}
