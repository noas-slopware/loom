import QtQuick
import Loom
import qs.DCommon.Common

// History with Roon's selection bar (Select, then count / play / ⋯ / Edit). Edit is Roon's history editor (docs: Library
// edits > History): Move plays (to another profile) and Delete plays (confirmed); both work on the rows' playOid, or on Select
// all of the whole history. Only the selected plays are touched, never a whole profile.
LibraryListPage {
    id: root
    signal toast(string text)
    signal playTrack(string oid)
    signal trackMenu(string oid, var item, var hint)
    rows: Roon.library("history")
    title: "My History"; noun: "plays"; showMore: true; sectionRole: "section"
    // Roon's "Played" column (format_date_time: "Just now", "N minutes ago", ... then the date; the cut-over
    // day counts are inferred), then "x% / m:ss" of the play (playedText).
    function played(iso) {
        const t = Date.parse(iso || "");
        if (isNaN(t)) return "";
        const m = Math.floor((Date.now() - t) / 60000);
        if (m < 1) return "Just now";
        if (m < 60) return m === 1 ? "1 minute ago" : m + " minutes ago";
        const h = Math.floor(m / 60);
        if (h < 24) return h === 1 ? "1 hour ago" : h + " hours ago";
        const d = Math.floor(h / 24);
        if (d < 7) return d === 1 ? "1 day ago" : d + " days ago";
        const dt = new Date(t);
        return Qt.formatDate(dt, dt.getFullYear() === new Date().getFullYear() ? "MMM d" : "MMM d, yyyy");
    }
    trailingOf: row => [root.played(row.playedAt), row.playedText || ""].filter(x => x).join("   ")
    // Roon's red marks on the track name.
    tagsOf: row => [].concat(row.isLive ? [{ text: "Live" }] : [], row.available === false ? [{ text: "Unavailable" }] : [], row.corrupt ? [{ text: "Corrupt" }] : [])
    // Roon's artist and album links in the row.
    signal openArtist(string key)
    signal openAlbum(string key)
    linksOf: row => {
        const out = [];
        const a = row.artists || [];
        for (let i = 0; i < a.length; ++i)
            out.push({ text: a[i].name, kind: "artist", key: a[i].key });
        if (a.length === 0 && row.subtitle)
            out.push({ text: row.subtitle, kind: "artist", key: "" });
        if (row.albumKey || row.album)
            out.push({ text: row.album || row.detail || "", kind: "album", key: row.albumKey || "" });
        return out.filter(l => l.text !== "");
    }
    onLinkActivated: (kind, key) => { if (kind === "artist") root.openArtist(key); else root.openAlbum(key); }
    emptyText: "You haven't played anything yet."
    selectRole: "playOid"; selSurface: "history"; selKind: "track"; selPage: "history"; selContext: "history"
    onActivated: row => root.playTrack(row.oid)
    onMoreRequested: (row, item) => root.trackMenu(row.oid, item, { context: "history", title: row.title, subtitle: row.subtitle, image: row.image })
    readonly property var otherProfiles: (Roon.profiles || []).filter(p => p.id !== Roon.profileId)
    // The text filter (docs: Browser views: History has the filter only, no heart, no Focus and no play) and the editor.
    property var bar: null
    function focusFilter() { if (bar) bar.focusFilter(); }
    function shotFilter(t) { if (bar) bar.shotFilter(t); }
    headerExtra: Component {
        BrowserBar {
            id: historyBar
            page: "history"
            hasFocus: false; hasHeart: false; hasPlay: false
            barWidth: root.width - root.margin * 2
            Component.onCompleted: root.bar = historyBar
            tools: Component {
                LoomButton {
                    variant: root.selecting ? "filled" : "tonal"
                    iconName: "checklist"
                    text: "Select"
                    buttonHeight: Style.buttonHeightXS
                    onClicked: root.sel.toggleMode()
                }
            }
        }
    }
    // Roon's history editor, opened by the bar's Edit: move the selected plays to another profile or delete them. It takes the
    // same selection the bar has (the rows' playOids, or Select all of the whole history).
    property int editCount: sel.all ? ((Roon.selectionBar || {}).surface === "history" ? (Roon.selectionBar.count || 0) : 0) : sel.keys.length
    function openEditor() { editDlg.get().chosen = ""; editDlg.get().open(); }
    function playArgs(extra) {
        const a = sel.all ? { page: "history", all: true, except: sel.exceptKeys } : { plays: sel.keys };
        return Object.assign(a, extra || {});
    }
    onEditRequested: openEditor()
    // Screenshot hook: the editor's two calls once (Move plays to a profile, Delete plays), as they go out for this selection.
    function shotFire() { Roon.muse("historyMove", root.playArgs({ profile: "98" })); Roon.muse("historyDelete", root.playArgs()); }
    // Screenshot hooks (Main.qml showPage history-delete / history-move).
    function openDeleteConfirm() { deleteDlg.get().open(); }
    function openMoveMenu() { openEditor(); moveDlg.get().open(); }
    Lazy {
        id: editDlg
        LoomDialog {
            id: editDlg
            property string chosen: ""
            heading: "History editor"
            dialogWidth: 480
            LineText {
                width: parent.width
                text: root.editCount === 1 ? "Editing 1 play" : "Editing " + root.editCount + " plays"
                color: Style.onSurfaceVariant
            }
            Column {
                width: parent.width
                spacing: Style.spacingS
                LoomButton {
                    variant: "tonal"; iconName: "drive_file_move"
                    text: root.editCount === 1 ? "Move 1 play" : "Move " + root.editCount + " plays"
                    enabled: root.editCount > 0 && root.otherProfiles.length > 0
                    onClicked: { editDlg.close(); moveDlg.get().open(); }
                }
                LineText {
                    width: parent.width
                    visible: root.otherProfiles.length === 0
                    text: "There is no other profile."
                    color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall
                }
            }
            Column {
                width: parent.width
                spacing: Style.spacingS
                LoomButton {
                    variant: "tonal"; iconName: "delete"; text: "Delete plays"
                    enabled: root.editCount > 0
                    onClicked: deleteDlg.get().open()
                }
                LineText {
                    width: parent.width
                    text: "Remove plays from your history."
                    color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: editDlg.close() } ]
        }
    }
    Lazy {
        id: moveDlg
        LoomDialog {
            id: moveDlg
            heading: root.editCount === 1 ? "Move 1 play" : "Move " + root.editCount + " plays"
            Repeater {
                model: root.otherProfiles
                delegate: ListRow {
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: 64
                    first: index === 0
                    last: index === root.otherProfiles.length - 1
                    onClicked: {
                        const n = root.editCount;
                        Roon.muse("historyMove", root.playArgs({ profile: modelData.oid }));
                        root.toast(n === 1 ? "Moved 1 play" : "Moved " + n + " plays");
                        moveDlg.close();
                        editDlg.item?.close();
                        root.closeSelection();
                    }
                    CoverArt { id: pav; width: 40; height: 40; circle: true; anchors.verticalCenter: parent.verticalCenter; imageKey: modelData.image || ""; placeholderText: Ui.initials(modelData.name || ""); requestSize: 80 }
                    LineText { anchors.left: pav.right; anchors.leftMargin: Style.spacingM; anchors.verticalCenter: parent.verticalCenter; text: modelData.name || ""; font.pixelSize: Style.fontSizeLarge }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: { moveDlg.close(); editDlg.get().open(); } } ]
        }
    }
    Lazy {
        id: deleteDlg
        ConfirmDialog {
            heading: "Delete history"
            message: root.editCount === 1 ? "Are you sure you want to remove 1 item from your play history?"
                                          : "Are you sure you want to remove " + root.editCount + " items from your play history?"
            confirmText: "Delete plays"
            onConfirmed: { Roon.muse("historyDelete", root.playArgs()); editDlg.item?.close(); root.closeSelection(); }
        }
    }
}
