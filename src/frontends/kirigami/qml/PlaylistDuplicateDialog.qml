import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// dialog_playlist_duplicate_warning (DT-121): before tracks are added to a playlist, Playlists::CheckDuplicate is
// asked (checkPlaylistDuplicates). With duplicates the dialog says so in Roon's words ("Duplicate track found" /
// "Duplicate tracks found", "This track is already in your "X" playlist.", "including 1 duplicate"), and the
// caller's add goes ahead only on "Add anyway". Without duplicates the add goes ahead at once.
//   check(playlistOid, kind, oids, proceed)   kind: media | performers | composers | performances | playlists
SheetDialog {
    id: root
    property string playlistOid: ""
    property var proceed: null
    property bool waiting: false
    readonly property var dup: Roon.playlistDuplicates || ({})
    readonly property bool mine: dup.playlist === playlistOid && playlistOid !== ""

    function check(playlist, kind, oids, andThen) {
        playlistOid = String(playlist);
        proceed = andThen;
        waiting = true;
        Roon.muse("checkPlaylistDuplicates", { playlist: playlistOid, kind: kind || "media", oids: oids || [] });
    }
    function finish(go) {
        const f = proceed;
        waiting = false;
        proceed = null;
        Roon.muse("clearPlaylistDuplicates", {});
        close();
        if (go && f)
            f();
    }
    onDupChanged: {
        if (!waiting || dup.playlist !== playlistOid || playlistOid === "")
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
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.finish(false) },
        Kirigami.Action { text: "Add anyway"; icon.name: "list-add"; onTriggered: root.finish(true) }
    ]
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
    }
}
