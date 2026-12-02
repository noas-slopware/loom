import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// dialog_playlist_duplicate_warning (DT-121): before tracks are added to a playlist, Playlists::CheckDuplicate is
// asked (checkPlaylistDuplicates). With duplicates the dialog says so in Roon's words ("Duplicate track found" /
// "Duplicate tracks found", "This track is already in your "X" playlist.", "including 1 duplicate"), and the
// caller's add goes ahead only on the dialog's add buttons. loomd words the buttons per Roon's case logic
// (`playlistDuplicates.buttons`: "Add anyway" / "Skip duplicates", "Don't add" / "Add anyway", "Add all tracks" /
// "Add only new tracks"); "Skip duplicates" and "Add only new tracks" call proceed(true) (itemAction excludeDuplicates),
// the others proceed(false). Without duplicates the add goes ahead at once.
//   check(playlistOid, kind, oids, proceed)   kind: media | performers | composers | performances | playlists
//   check("", kind, oids, proceed, name)      "New playlist": the Core checks the selection against itself
//                                             (checkPlaylistDuplicates {newPlaylist: true, name}), the words are the same
SheetDialog {
    id: root
    property string playlistOid: ""
    property var proceed: null
    property bool waiting: false
    readonly property var dup: Roon.playlistDuplicates || ({})
    property string newName: ""        // set for a New playlist check (no playlist oid yet)
    // Whether the answer in `dup` is for the add being waited on. A function, not a binding: it runs inside
    // onDupChanged, where a binding on `dup` would still hold its old value.
    function isMine(d) {
        return newName !== "" ? (d.playlist || "") === "" && d.name === newName
                              : d.playlist === playlistOid && playlistOid !== "";
    }

    function check(playlist, kind, oids, andThen, name) {
        playlistOid = String(playlist);
        newName = name ? String(name) : "";
        proceed = andThen;
        waiting = true;
        waitTimer.restart();
        Roon.muse("checkPlaylistDuplicates", newName !== "" ? { newPlaylist: true, name: newName, kind: kind || "media", oids: oids || [] }
                                                            : { playlist: playlistOid, kind: kind || "media", oids: oids || [] });
    }
    // The Core never answers a check it has no ids for: the add goes ahead as asked then.
    Timer { id: waitTimer; interval: 3000; onTriggered: if (root.waiting && !root.visible) root.finish(true) }
    function finish(go, exclude) {
        const f = proceed;
        waitTimer.stop();
        waiting = false;
        proceed = null;
        Roon.muse("clearPlaylistDuplicates", {});
        close();
        if (go && f)
            f(!!exclude);
    }
    onDupChanged: {
        if (!waiting || !isMine(dup))
            return;
        if ((dup.duplicates || 0) > 0 && dup.title)
            open();
        else if (dup.status !== undefined)
            finish(true);
    }
    // Screenshot hook: the dialog as loomd words it, without a pending add.
    function shotShow(n) { playlistOid = String(Roon.playlistDuplicates.playlist || ""); waiting = true; open(); }

    title: dup.title || "Duplicate tracks found"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    onClosed: if (waiting) { waiting = false; proceed = null; Roon.muse("clearPlaylistDuplicates", {}); }
    readonly property var buttons: (dup.buttons && dup.buttons.length > 0) ? dup.buttons : [{ label: "Cancel", action: "cancel" }, { label: "Add anyway", action: "add" }]
    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: root.dup.text || "" }
        Controls.Label {
            Layout.fillWidth: true
            visible: !!root.dup.detail
            text: root.dup.detail || ""
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
        }
        Flow {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            layoutDirection: Qt.RightToLeft
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.buttons
                delegate: Controls.Button {
                    required property var modelData
                    text: modelData.label || ""
                    highlighted: modelData.action === "add" || modelData.action === "addNew"
                    onClicked: root.finish(modelData.action !== "cancel", modelData.action === "addNew")
                }
            }
        }
    }
}
