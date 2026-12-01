import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's track grouping editor (win_albumizer, "Edit track grouping"; ED-151 and its dialogs ED-152..157), opened by the album
// editor's Options tab ("Missing or extra tracks", "Merge albums") and by "Group tracks" on tracks. It edits loomd's session
// (prop `albumizer`): two panes, "Edit discs" and "Edit tracks - Disc N" (a tab bar on a phone), the summary line, the
// duplicate warning, and the footer "Revert changes", "Cancel", "Create album (N discs, N tracks)".
// openFor(args): {albums: [oid...]} or {tracks: [oid...]}, or the string "a~oid,oid" / "t~oid,oid" (screenshot hooks, which
// cannot carry ':'); a third part ("a~13863~find") opens one of the sub dialogs: find, add, merge, move, rmdisc, rmtrack,
// renumdisc, renumtrack, revert, save.
IdentifyFrame {
    id: root
    maxUnits: 84
    readonly property var info: Roon.albumizer || ({})
    readonly property var discs: info.discs && info.discs.length !== undefined ? Array.from(info.discs) : []
    readonly property var discNumbers: discs.map(d => d.mediaNumber)
    readonly property bool loaded: !info.loading && !info.failed && discs.length > 0
    readonly property bool saving: !!info.saving
    property int curDisc: 0
    property int tab: 0                  // a phone shows one pane at a time: 0 discs, 1 tracks
    property bool fixDismissed: false    // "Skip" or "Organize discs" was answered
    property bool saveAsked: true        // the save confirm ("Are you sure?") is answered until Save is pressed again
    property var askYes: null

    function parse(args) {
        if (typeof args !== "string")
            return { call: args || ({}), shot: "" };
        const p = args.split("~");
        const ids = (p[1] || "").split(",").filter(s => s !== "");
        return { call: p[0] === "t" ? { tracks: ids } : { albums: ids }, shot: p[2] || "" };
    }
    function openFor(args) {
        const a = parse(args);
        curDisc = 0;
        tab = 0;
        fixDismissed = false;
        saveAsked = true;
        discPane.checked = ({});
        trackPane.checked = ({});
        followCurrent();
        Roon.muse("albumizerStart", a.call);
        open();
        if (a.shot !== "")
            Qt.callLater(() => root.shot(a.shot));
    }
    // Screenshot hook: the sub dialogs as the toolbar buttons open them (the first disc and the first two tracks ticked).
    function shot(spec) {
        if (discs.length === 0)
            return;
        const go = spec.endsWith("+go");   // also press the dialog's confirming button
        const what = go ? spec.slice(0, -3) : spec;
        const d0 = discs[0];
        discPane.checked = ({ [d0.mediaNumber]: true });
        const tr = d0.tracks || [];
        const c = {};
        for (let i = 0; i < Math.min(2, tr.length); ++i) c[String(tr[i].oid)] = true;
        trackPane.checked = c;
        curDisc = d0.mediaNumber;
        if (what === "find") openFind();
        else if (what === "add") addDlg.openFor((root.info.findMissing && root.info.findMissing.results || []).slice(0, 2).map(r => String(r.track)), discNumbers);
        else if (what === "merge") openMerge();
        else if (what === "move") openMove();
        else if (what === "rmdisc") askRemoveDiscs();
        else if (what === "rmtrack") askRemoveTracks();
        else if (what === "renumdisc") askRenumberDiscs();
        else if (what === "renumtrack") askRenumberTracks();
        else if (what === "revert") askRevert();
        else if (what === "save") save();
        else if (what === "tab") tab = 1;
        if (go) {
            if (what === "merge") mergeDlg.submit();
            else if (what === "move") moveDlg.submit();
            else if (what === "add") addDlg.submit();
            else if (what === "find") findDlg.addRequested(findDlg.checkedOids);
            else confirm.accept();
        }
    }

    function ask(title, text, yes) {
        confirm.title = title;
        confirm.subtitle = text;
        askYes = yes;
        confirm.open();
    }
    function askRenumberDiscs() {
        ask("Re-number discs?", "This will re-number the discs from 1 to " + discs.length + " according to the current order on the screen. Are you sure?",
            () => Roon.muse("albumizerRenumberDiscs"));
    }
    function askRenumberTracks() {
        const d = trackPane.disc;
        ask("Re-number tracks?", "This will re-number the tracks on disc " + curDisc + " from 1 to " + (d ? d.tracks.length : 0) + " according to the current order on the screen. Are you sure?",
            () => Roon.muse("albumizerRenumberTracks", { disc: root.curDisc }));
    }
    function askRemoveDiscs() {
        const n = discPane.checkedNumbers;
        if (n.length === 0) return;
        ask(n.length === 1 ? "Remove disc?" : "Remove discs?",
            n.length === 1 ? "This will remove 1 disc from this album. Are you sure?" : "This will remove " + n.length + " discs from this album. Are you sure?",
            () => Roon.muse("albumizerRemoveDiscs", { discs: n }));
    }
    function askRemoveTracks() {
        const o = trackPane.checkedOids;
        if (o.length === 0) return;
        ask(o.length === 1 ? "Remove track?" : "Remove tracks?",
            o.length === 1 ? "This will remove 1 track from this album. Are you sure?" : "This will remove " + o.length + " tracks from this album. Are you sure?",
            () => Roon.muse("albumizerRemoveTracks", { tracks: o }));
    }
    function askRevert() {
        ask("Revert changes?", "This will revert all changes made on this screen.", () => Roon.muse("albumizerRevert"));
    }
    function openFind() { findDlg.openFor(); }
    function openMerge() {
        const n = discPane.checkedNumbers;
        if (n.length === 0) return;
        let count = 0;
        for (const d of discs) if (n.indexOf(d.mediaNumber) >= 0) count += d.trackCount || 0;
        mergeDlg.openFor(n, discNumbers, count);
    }
    function openMove() {
        const o = trackPane.checkedOids;
        if (o.length > 0) moveDlg.openFor(o, discNumbers, curDisc);
    }
    function pickDisc(n) {
        curDisc = n;
        Roon.muse("albumizerSelectDisc", { disc: n });
        if (root.narrow)
            tab = 1;
    }
    // "Create album": the order warning first when the order was changed without re-numbering (ED-157).
    function save() {
        if (info.renumberWarning) {
            renumberDlg.open();
            return;
        }
        saveAsked = false;
        Roon.muse("albumizerSave", {});
    }
    // loomd's current disc follows the prop (a sort or a removal moves it).
    function followCurrent() {
        if (discNumbers.indexOf(curDisc) < 0)
            curDisc = discNumbers.indexOf(info.currentDisc) >= 0 ? info.currentDisc : (discNumbers.length > 0 ? discNumbers[0] : 0);
    }
    onDiscsChanged: followCurrent()
    onInfoChanged: {
        if (!visible)
            return;
        if (info.saved) {
            // Roon opens the new album (GMS_go_album_details); loomd gives its AlbumId as `albumKey` (the oid alone cannot open it).
            const key = String(info.albumKey || "");
            close();
            if (key !== "" && Router.window)
                Router.window.openAlbum(key);
        }
    }

    title: info.title || "Edit track grouping"
    footerNote: saving ? "Saving changes." : ""
    primary: saveAction
    actions: [
        Kirigami.Action {
            text: "Revert changes"
            icon.name: "edit-undo"
            enabled: root.loaded && !root.saving && (!!root.info.isEdited || !!root.info.didReorderAny)
            onTriggered: root.askRevert()
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            id: saveAction
            // "Create album" + " (N discs, N tracks)": loomd's saveLabel.
            text: root.info.saveLabel || "Create album"
            icon.name: "document-save"
            enabled: root.loaded && !root.saving
            onTriggered: root.save()
        }
    ]
    onClosed: Roon.muse("albumizerClear")

    // ---- Roon's confirms
    Kirigami.PromptDialog {
        padding: Kirigami.Units.largeSpacing * 2
        id: confirm
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: { const f = root.askYes; root.askYes = null; if (f) f(); }
    }
    // dialog_albumizer_confirm_fix_duplicates
    Kirigami.PromptDialog {
        padding: Kirigami.Units.largeSpacing * 2
        title: "Organize discs?"
        subtitle: root.info.confirmFixDuplicates ? (root.info.confirmFixDuplicates.text + "\n\n" + root.info.confirmFixDuplicates.text2) : ""
        visible: root.visible && !!root.info.confirmFixDuplicates && !root.fixDismissed
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action {
                text: root.info.confirmFixDuplicates ? root.info.confirmFixDuplicates.skip : "Skip"
                icon.name: "dialog-cancel"
                onTriggered: root.fixDismissed = true
            },
            Kirigami.Action {
                text: root.info.confirmFixDuplicates ? root.info.confirmFixDuplicates.organize : "Organize discs"
                icon.name: "dialog-ok"
                onTriggered: { root.fixDismissed = true; Roon.muse("albumizerOrganize"); }
            }
        ]
        onClosed: root.fixDismissed = true
    }
    // dialog_albumizer_renumber_warning
    Kirigami.PromptDialog {
        padding: Kirigami.Units.largeSpacing * 2
        id: renumberDlg
        title: root.info.renumberWarning ? root.info.renumberWarning.title : "Save without re-numbering?"
        subtitle: root.info.renumberWarning ? root.info.renumberWarning.text : ""
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: renumberDlg.close() },
            Kirigami.Action {
                text: "Save"
                icon.name: "document-save"
                onTriggered: { renumberDlg.close(); root.saveAsked = false; Roon.muse("albumizerSave", {}); }
            },
            Kirigami.Action {
                text: root.info.renumberWarning ? root.info.renumberWarning.renumberAndSave : "Re-number and save"
                icon.name: "format-list-ordered"
                onTriggered: { renumberDlg.close(); root.saveAsked = false; Roon.muse("albumizerSave", { renumber: true }); }
            }
        ]
    }
    // "Are you sure?" for an album with duplicate disc and track numbers (confirmSave).
    Kirigami.PromptDialog {
        padding: Kirigami.Units.largeSpacing * 2
        title: root.info.confirmSave ? root.info.confirmSave.title : "Are you sure?"
        subtitle: root.info.confirmSave ? root.info.confirmSave.text : ""
        visible: root.visible && !!root.info.confirmSave && !root.saveAsked
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: { root.saveAsked = true; Roon.muse("albumizerSave", { confirmDuplicates: true }); }
        onRejected: root.saveAsked = true
        onClosed: root.saveAsked = true
    }

    AlbumizerFindDialog {
        id: findDlg
        albumizer: root.info
        onAddRequested: oids => addDlg.openFor(oids, root.discNumbers)
    }
    AlbumizerAddTracksDialog { id: addDlg; onAdded: findDlg.close() }
    FileTagsDialog { id: tagsDlg }
    AlbumizerMergeDialog { id: mergeDlg }
    AlbumizerMoveDialog { id: moveDlg }

    // ---- The body
    Item {
        implicitWidth: root.preferredWidth
        implicitHeight: root.bodyHeight
        ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Layout.bottomMargin: 0
            spacing: Kirigami.Units.smallSpacing
            visible: root.loaded
            Controls.Label {
                Layout.fillWidth: true
                visible: !!root.info.summary
                text: root.info.summary || ""
                wrapMode: Text.WrapAnywhere
                color: Kirigami.Theme.disabledTextColor
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !!root.info.warning
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon { source: "dialog-warning"; color: Kirigami.Theme.negativeTextColor; implicitWidth: Kirigami.Units.iconSizes.small; implicitHeight: implicitWidth }
                Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Kirigami.Theme.negativeTextColor; text: root.info.warning || "" }
            }
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Kirigami.Units.gridUnit * 3
            visible: !!root.info.loading || (!root.info.failed && root.discs.length === 0)
            running: visible
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !!root.info.failed
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: "The track information could not be loaded."
        }

        Controls.TabBar {
            Layout.fillWidth: true
            visible: root.loaded && root.narrow
            currentIndex: root.tab
            onCurrentIndexChanged: root.tab = currentIndex
            Controls.TabButton { text: "Edit discs" }
            Controls.TabButton { text: "Edit tracks - Disc " + root.curDisc }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.loaded
            spacing: Kirigami.Units.largeSpacing
            AlbumizerDiscPane {
                id: discPane
                Layout.fillHeight: true
                Layout.fillWidth: root.narrow
                Layout.preferredWidth: root.narrow ? -1 : Math.max(Kirigami.Units.gridUnit * 19, root.preferredWidth * 0.34)
                visible: !root.narrow || root.tab === 0
                info: root.info
                curDisc: root.curDisc
                onPickDisc: n => root.pickDisc(n)
                onRenumberRequested: root.askRenumberDiscs()
                onMergeRequested: root.openMerge()
                onRemoveRequested: root.askRemoveDiscs()
                onFindRequested: root.openFind()
            }
            Kirigami.Separator { Layout.fillHeight: true; visible: !root.narrow }
            AlbumizerTrackPane {
                id: trackPane
                Layout.fillHeight: true
                Layout.fillWidth: true
                visible: !root.narrow || root.tab === 1
                info: root.info
                curDisc: root.curDisc
                narrow: root.narrow
                onRenumberRequested: root.askRenumberTracks()
                onMoveRequested: root.openMove()
                onRemoveRequested: root.askRemoveTracks()
                onTagsRequested: (tags, title) => tagsDlg.openFor(tags, title)
            }
        }
    }
    }
}
