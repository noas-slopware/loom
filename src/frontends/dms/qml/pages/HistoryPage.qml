import QtQuick
import Loom

// History with Roon's selection bar (Select, then count / play / ⋯ / Edit). Edit is Roon's history editor (docs: Library
// edits > History): Move plays (to another profile) and Delete plays (confirmed); both work on the rows' playOid, or on Select
// all of the whole history. Only the selected plays are touched, never a whole profile.
LibraryListPage {
    id: root
    signal toast(string text)
    signal playTrack(string oid)
    signal trackMenu(string oid, var item, var hint)
    rows: Roon.library("history")
    title: "History"; noun: "plays"; showMore: true; sectionRole: "section"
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
                DButton {
                    variant: root.selecting ? "filled" : "tonal"
                    iconName: "checklist"
                    text: "Select"
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: root.sel.toggleMode()
                }
            }
        }
    }
    // Roon's history editor, opened by the bar's Edit: move the selected plays to another profile or delete them. It takes the
    // same selection the bar has (the rows' playOids, or Select all of the whole history).
    property int editCount: sel.all ? ((Roon.selectionBar || {}).surface === "history" ? (Roon.selectionBar.count || 0) : 0) : sel.keys.length
    function openEditor() { editDlg.chosen = ""; editDlg.open(); }
    function playArgs(extra) {
        const a = sel.all ? { page: "history", all: true, except: sel.exceptKeys } : { plays: sel.keys };
        return Object.assign(a, extra || {});
    }
    onEditRequested: openEditor()
    // Screenshot hook: the editor's two calls once (Move plays to a profile, Delete plays), as they go out for this selection.
    function shotFire() { Roon.muse("historyMove", root.playArgs({ profile: "98" })); Roon.muse("historyDelete", root.playArgs()); }
    // Screenshot hooks (Main.qml showPage history-delete / history-move).
    function openDeleteConfirm() { deleteDlg.open(); }
    function openMoveMenu() { openEditor(); }
    DDialog {
        id: editDlg
        property string chosen: ""
        heading: "History editor"
        dialogWidth: 480
        StyledText {
            width: parent.width
            text: root.editCount === 1 ? "Editing 1 play" : "Editing " + root.editCount + " plays"
            color: Theme.onSurfaceVariant
        }
        Column {
            width: parent.width
            spacing: Ui.spacingS
            Row {
                width: parent.width
                spacing: Ui.spacingM
                ChoiceField {
                    id: profileChoice
                    anchors.verticalCenter: parent.verticalCenter
                    fieldWidth: parent.width - moveBtn.width - Ui.spacingM
                    enabled: root.otherProfiles.length > 0
                    placeholder: "Choose a profile"
                    value: editDlg.chosen
                    options: root.otherProfiles.map(p => ({ value: p.oid, label: p.name }))
                    onChoose: v => editDlg.chosen = v
                }
                DButton {
                    id: moveBtn
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "tonal"; iconName: "drive_file_move"; text: "Move plays"
                    enabled: root.editCount > 0 && editDlg.chosen !== ""
                    onClicked: {
                        const n = root.editCount;
                        Roon.muse("historyMove", root.playArgs({ profile: editDlg.chosen }));
                        root.toast(n === 1 ? "Moved 1 play" : "Moved " + n + " plays");
                        editDlg.close();
                        root.closeSelection();
                    }
                }
            }
            StyledText {
                width: parent.width
                text: root.otherProfiles.length > 0 ? "Move plays to another profile." : "There is no other profile."
                color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall
            }
        }
        Column {
            width: parent.width
            spacing: Ui.spacingS
            DButton {
                variant: "tonal"; iconName: "delete"; text: "Delete plays"
                enabled: root.editCount > 0
                onClicked: deleteDlg.open()
            }
            StyledText {
                width: parent.width
                text: "Remove plays from your history."
                color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: editDlg.close() } ]
    }
    ConfirmDialog {
        id: deleteDlg
        heading: "Delete history"
        message: root.editCount === 1 ? "Are you sure you want to remove 1 item from your play history?"
                                      : "Are you sure you want to remove " + root.editCount + " items from your play history?"
        confirmText: "Delete plays"
        onConfirmed: { Roon.muse("historyDelete", root.playArgs()); editDlg.close(); root.closeSelection(); }
    }
}
