import QtQuick
import Loom

// History with Roon's History editor (docs: Library edits > History): "History editor" turns on the selection, the bar
// reads "Editing N plays" with Move plays (to another profile) and Delete plays (confirmed); both work on the rows'
// playOid. Only the selected plays are touched, never a whole profile.
LibraryListPage {
    id: root
    signal toast(string text)
    signal playTrack(string oid)
    signal trackMenu(string oid, var item, var hint)
    rows: Roon.library("history")
    title: "History"; noun: "plays"; showMore: true; sectionRole: "section"
    emptyText: "You haven't played anything yet."
    selectRole: "playOid"
    selectionLabel: selectedCount === 1 ? "Editing 1 play" : "Editing " + selectedCount + " plays"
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
                DButton {
                    variant: root.selecting ? "filled" : "tonal"
                    iconName: "edit"
                    text: "History editor"
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: { root.selecting = !root.selecting; root.clearSelection(); }
                }
            }
        }
    }
    selectionActions: Component {
        Row {
            spacing: Ui.spacingXS
            DButton {
                id: moveBtn
                variant: "tonal"; buttonHeight: Ui.buttonHeightS; iconName: "drive_file_move"; text: "Move plays"; showLabel: root.width >= 640
                enabled: root.selectedCount > 0 && root.otherProfiles.length > 0
                tooltip: root.otherProfiles.length > 0 ? "Move plays to another profile." : "There is no other profile."
                onClicked: moveMenu.open()
                DMenu {
                    id: moveMenu
                    y: -height - Ui.spacingXS
                    items: [{ header: true, text: root.selectedCount === 1 ? "Move 1 play" : "Move " + root.selectedCount + " plays" }]
                        .concat(root.otherProfiles.map((p, i) => ({ text: p.name, icon: "person", action: String(i) })))
                    onTriggered: a => {
                        const p = root.otherProfiles[parseInt(a)];
                        if (!p) return;
                        const keys = Object.keys(root.selection), n = keys.length;
                        Roon.muse("historyMove", { plays: keys, profile: p.oid });
                        root.toast(n === 1 ? "Moved 1 play" : "Moved " + n + " plays");
                        root.closeSelection();
                    }
                }
            }
            DButton {
                variant: "tonal"; buttonHeight: Ui.buttonHeightS; iconName: "delete"; text: "Delete plays"; showLabel: root.width >= 640
                enabled: root.selectedCount > 0
                tooltip: "Remove plays from your history."
                onClicked: deleteDlg.open()
            }
        }
    }
    // Screenshot hooks (Main.qml showPage history-delete / history-move).
    function openDeleteConfirm() { deleteDlg.open(); }
    function openMoveMenu() { /* the menu hangs under the bar's button: opened by a click in the hook run */ }
    ConfirmDialog {
        id: deleteDlg
        heading: "Delete history"
        message: root.selectedCount === 1 ? "Are you sure you want to remove 1 item from your play history?"
                                          : "Are you sure you want to remove " + root.selectedCount + " items from your play history?"
        confirmText: "Delete plays"
        onConfirmed: { Roon.muse("historyDelete", { plays: Object.keys(root.selection) }); root.closeSelection(); }
    }
}
