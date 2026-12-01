import QtQuick
import Loom

// What Roon's selection bar does with library tracks or albums, as the bar's `actions`: play (Play now, Add next, Queue), the
// "more" menu (Hide / Unhide and the "Your file" actions), Edit and Delete. `picked` is the selected rows ({oid, key, hidden}).
// Edit and Delete act on one item: loomd's editLoad and previewDelete take one object, so they wait for a single selection.
// (Merge has no call in loomd yet, so there is no button for it.) `finished` asks the page to close its selection.
Row {
    id: root
    // "track" or "album".
    property string kind: "track"
    property var picked: []
    readonly property int count: picked.length
    readonly property bool album: kind === "album"
    readonly property var oids: picked.map(r => String(r.oid))
    readonly property bool allHidden: count > 0 && picked.every(r => !!r.hidden)
    // Whether the bar has the room for the Play now label.
    property bool wide: true
    signal finished
    spacing: Ui.spacingXS
    objectName: "libSelActions"
    // Screenshot hook: every action once with the selection kept (the mock log shows each call); Edit and Delete only for one item.
    property bool keep: false
    function done() { if (!keep) finished(); }
    function shotFire() {
        keep = true;
        play("now"); play("next"); play("queue");
        for (const a of ["libHide", "libReScan", "libReIdentify", "libReAnalyze"]) moreMenu.triggered(a);
        if (count === 1) { Ui.editRequested(kind, oids[0]); Roon.requestRemoveFromLibrary(kind, oids[0]); }
        keep = false;
    }

    function noun(one) { return (album ? "album" : "track") + (one ? "" : "s"); }
    function play(how) {
        if (count === 0)
            return;
        if (!album) {
            Roon.playHome("tracks", oids.join(","), how);
        } else {
            // Albums go one by one, in the order the queue should end up with: the first one starts, the rest follow it.
            const keys = picked.map(r => String(r.key)).filter(k => k !== "");
            if (how === "next") keys.reverse();
            keys.forEach((k, i) => Roon.playAlbum(k, how === "now" ? (i === 0 ? "now" : "queue") : how));
        }
        done();
    }

    DButton { variant: "tonal"; buttonHeight: Ui.buttonHeightS; iconName: "play_arrow"; text: "Play now"; showLabel: root.wide; enabled: root.count > 0; onClicked: root.play("now") }
    DIconButton { icon: "playlist_play"; tooltip: "Add next"; enabled: root.count > 0; onClicked: root.play("next") }
    DIconButton { icon: "queue_music"; tooltip: "Queue"; enabled: root.count > 0; onClicked: root.play("queue") }
    DIconButton {
        icon: "more_horiz"; tooltip: "More"; enabled: root.count > 0
        onClicked: moreMenu.open()
        DMenu {
            id: moreMenu
            y: -height - Ui.spacingXS
            items: [{ text: (root.allHidden ? "Unhide " : "Hide ") + root.noun(root.count === 1), icon: root.allHidden ? "visibility" : "visibility_off", action: "libHide" },
                    { header: true, text: "Your file" },
                    { text: "Rescan " + root.noun(root.count === 1), icon: "refresh", action: "libReScan" },
                    { text: "Re-identify " + root.noun(root.count === 1), icon: "manage_search", action: "libReIdentify" },
                    { text: "Re-analyze " + root.noun(root.count === 1), icon: "graphic_eq", action: "libReAnalyze" }]
            onTriggered: a => {
                Roon.muse(a, a === "libHide" ? { kind: root.kind, oids: root.oids, hide: !root.allHidden } : { kind: root.kind, oids: root.oids });
                root.done();
            }
        }
    }
    DIconButton {
        icon: "edit"
        tooltip: root.count > 1 ? "Edit one " + (root.album ? "album" : "track") + " at a time." : "Edit"
        enabled: root.count === 1
        onClicked: { Ui.editRequested(root.kind, root.oids[0]); root.done(); }
    }
    DIconButton {
        icon: "delete"
        tooltip: root.count > 1 ? "Delete one " + (root.album ? "album" : "track") + " at a time." : "Delete"
        enabled: root.count === 1
        onClicked: { Roon.requestRemoveFromLibrary(root.kind, root.oids[0]); root.done(); }
    }
}
