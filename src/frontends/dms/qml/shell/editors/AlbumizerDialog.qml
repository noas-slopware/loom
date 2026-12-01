import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's win_albumizer "Edit track grouping" (correction.broo) and its dialogs: add tracks, find missing tracks, merge discs,
// move tracks, confirm fix duplicates, the renumber warning, and the File tags dialog of a row. begin({albums} | {tracks})
// sends albumizerStart; the whole state is the `albumizer` prop (discs are named by their media number, tracks by oid).
DDialog {
    id: root
    readonly property var az: Roon.albumizer || ({})
    readonly property var discs: az.discs || []
    readonly property var cur: discs.find(d => d.mediaNumber === az.currentDisc) || discs[0] || ({})
    property var pickedDiscs: []
    property var pickedTracks: []
    heading: az.title || "Edit track grouping"
    dialogWidth: 980
    closePolicy: Popup.NoAutoClose
    function begin(what) {
        if (what.albums && what.albums.length > 150) { tooMany.open(); return; }
        pickedDiscs = []; pickedTracks = [];
        Roon.muse("albumizerStart", what);
        open();
    }
    onClosed: Roon.muse("albumizerClear")
    onAzChanged: {
        if (!visible) return;
        if (az.saved) { close(); return; }
        if (az.confirmFixDuplicates) fixDup.open();
        if (az.renumberWarning) renumberWarn.open();
        if (az.confirmSave) sure.open();
    }
    function len(s) { s = Math.round(s || 0); return Math.floor(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + (s % 60); }
    function togglePick(list, v) { return list.indexOf(v) >= 0 ? list.filter(x => x !== v) : list.concat([v]); }

    StyledText { visible: !!root.az.loading; text: "Loading..."; color: Theme.onSurfaceVariant }
    StyledText { visible: !!root.az.warning; width: parent.width; text: root.az.warning || ""; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    StyledText { visible: !!root.az.summary; width: parent.width; text: root.az.summary || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    Flow {
        width: parent.width
        spacing: Ui.spacingL
        // --- Edit discs ---------------------------------------------------------------------------
        Column {
            width: Ui.compact ? root.availableWidth : 300
            spacing: Ui.spacingXS
            StyledText { text: "Edit discs"; font.weight: Ui.fontWeightMedium; color: Theme.primary }
            Flow {
                width: parent.width
                spacing: 2
                DIconButton { icon: "format_list_numbered"; tooltip: "Re-number discs"; enabled: !!root.az.canRenumberDiscs; onClicked: renumberDiscs.open() }
                DIconButton { icon: "sort"; tooltip: "Sort discs"; enabled: !!root.az.canSortDiscs; onClicked: Roon.muse("albumizerSortDiscs") }
                DIconButton { icon: "call_merge"; tooltip: "Merge"; enabled: root.pickedDiscs.length > 0 && root.discs.length > 1; onClicked: merge.open() }
                DIconButton { icon: "delete"; tooltip: "Delete"; enabled: root.pickedDiscs.length > 0; onClicked: removeDiscs.open() }
                DIconButton { icon: "auto_fix_high"; tooltip: "Organize discs"; enabled: !!root.az.hasDuplicates; onClicked: Roon.muse("albumizerOrganize") }
                DIconButton { visible: root.az.supportsFileSearch !== false; icon: "search"; tooltip: "Find missing tracks"; onClicked: findMissing.begin() }
            }
            Repeater {
                model: root.discs
                delegate: ListRow {
                    id: dr
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: drCol.implicitHeight + Ui.spacingM * 2
                    first: index === 0
                    last: index === root.discs.length - 1
                    selected: modelData.mediaNumber === root.az.currentDisc
                    onClicked: Roon.muse("albumizerSelectDisc", { disc: dr.modelData.mediaNumber })
                    DCheck { id: dck; width: 32; anchors.verticalCenter: parent.verticalCenter; checked: root.pickedDiscs.indexOf(dr.modelData.mediaNumber) >= 0; onToggled: root.pickedDiscs = root.togglePick(root.pickedDiscs, dr.modelData.mediaNumber) }
                    Column {
                        id: drCol
                        anchors.left: dck.right; anchors.right: dUpDown.left; anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: dr.modelData.title || ("Disc " + dr.modelData.mediaNumber); font.weight: Ui.fontWeightMedium }
                        StyledText { width: parent.width; text: (dr.modelData.trackCount === 1 ? "1 track" : dr.modelData.trackCount + " tracks") + " · " + root.len(dr.modelData.lengthSeconds); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                        Repeater { model: dr.modelData.markers || []; delegate: StyledText { required property string modelData; text: modelData; font.pixelSize: Ui.fontSizeSmall; color: modelData === "Currently editing" ? Theme.primary : Theme.error } }
                    }
                    Column {
                        id: dUpDown
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        DIconButton { icon: "keyboard_arrow_up"; tooltip: "Move up"; buttonSize: 28; enabled: dr.index > 0; onClicked: Roon.muse("albumizerMoveDisc", { from: dr.index, to: dr.index - 1 }) }
                        DIconButton { icon: "keyboard_arrow_down"; tooltip: "Move down"; buttonSize: 28; enabled: dr.index < root.discs.length - 1; onClicked: Roon.muse("albumizerMoveDisc", { from: dr.index, to: dr.index + 1 }) }
                    }
                }
            }
        }
        // --- the current disc's tracks ---------------------------------------------------------------
        Column {
            width: Ui.compact ? root.availableWidth : root.availableWidth - 300 - Ui.spacingL
            spacing: Ui.spacingXS
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                StyledText { height: 40; text: root.cur.title || ""; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                StyledText { height: 40; text: "Disc number"; color: Theme.onSurfaceVariant }
                DTextField { width: 60; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly; text: String(root.cur.mediaNumber || ""); onAccepted: Roon.muse("albumizerSetDisc", { disc: root.cur.mediaNumber, mediaNumber: parseInt(text) }) }
                DIconButton { icon: "format_list_numbered"; tooltip: "Re-number tracks"; enabled: !!root.cur.canRenumberTracks; onClicked: Roon.muse("albumizerRenumberTracks", { disc: root.cur.mediaNumber }) }
                DIconButton { icon: "sort"; tooltip: "Sort tracks"; enabled: !!root.cur.canSortTracks; onClicked: Roon.muse("albumizerSortTracks", { disc: root.cur.mediaNumber }) }
                DIconButton { icon: "drive_file_move"; tooltip: "Move"; enabled: root.pickedTracks.length > 0; onClicked: move.open() }
                DIconButton { icon: "delete"; tooltip: "Delete"; enabled: root.pickedTracks.length > 0; onClicked: { Roon.muse("albumizerRemoveTracks", { tracks: root.pickedTracks }); root.pickedTracks = []; } }
            }
            Repeater {
                model: root.cur.tracks || []
                delegate: ListRow {
                    id: tr
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: 56
                    interactive: false
                    first: index === 0
                    last: index === (root.cur.tracks || []).length - 1
                    restColor: modelData.duplicate ? Theme.errorContainer : modelData.edited ? Theme.secondaryContainer : Theme.surfaceContainerLow
                    DCheck { id: tck; width: 32; anchors.verticalCenter: parent.verticalCenter; checked: root.pickedTracks.indexOf(tr.modelData.oid) >= 0; onToggled: root.pickedTracks = root.togglePick(root.pickedTracks, tr.modelData.oid) }
                    DTextField {
                        id: tnum
                        anchors.left: tck.right; anchors.verticalCenter: parent.verticalCenter
                        width: 52; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly
                        text: String(tr.modelData.trackNumber || "")
                        onAccepted: Roon.muse("albumizerSetTrack", { track: tr.modelData.oid, trackNumber: parseInt(text) })
                    }
                    Column {
                        anchors.left: tnum.right; anchors.leftMargin: Ui.spacingS; anchors.right: tBtns.left; anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: tr.modelData.title || "" }
                        StyledText { width: parent.width; text: [tr.modelData.artist, tr.modelData.album, tr.modelData.duration].filter(x => !!x).join(" · "); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    }
                    Row {
                        id: tBtns
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        DIconButton { icon: "info"; tooltip: "File tags"; buttonSize: 32; onClicked: fileTags.begin(tr.modelData.oid) }
                        DIconButton { icon: "keyboard_arrow_up"; tooltip: "Move up"; buttonSize: 32; enabled: tr.index > 0; onClicked: Roon.muse("albumizerMoveTrack", { disc: root.cur.mediaNumber, from: tr.index, to: tr.index - 1 }) }
                        DIconButton { icon: "keyboard_arrow_down"; tooltip: "Move down"; buttonSize: 32; enabled: tr.index < (root.cur.tracks || []).length - 1; onClicked: Roon.muse("albumizerMoveTrack", { disc: root.cur.mediaNumber, from: tr.index, to: tr.index + 1 }) }
                    }
                }
            }
        }
    }
    buttons: [
        DButton { id: revBtn; variant: "text"; text: "Revert changes"; enabled: !!root.az.isEdited; onClicked: revertAll.open() },
        Item { width: Math.max(0, root.availableWidth - revBtn.width - cBtn.width - sBtn.width - Ui.spacingS * 3); height: 1 },
        DButton { id: cBtn; variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { id: sBtn; variant: "filled"; text: root.az.saving ? "Saving" : (root.az.saveLabel || "Create album"); enabled: !root.az.saving && root.discs.length > 0; onClicked: Roon.muse("albumizerSave", {}) }
    ]

    ConfirmDialog { id: revertAll; heading: "Revert changes?"; message: "This will revert all changes made on this screen."; confirmText: "Yes"; cancelText: "No"; onConfirmed: Roon.muse("albumizerRevert") }
    ConfirmDialog { id: renumberDiscs; heading: "Re-number discs?"; message: "This will re-number the discs from 1 to " + root.discs.length + " according to the current order on the screen. Are you sure?"; confirmText: "Yes"; cancelText: "No"; onConfirmed: Roon.muse("albumizerRenumberDiscs") }
    ConfirmDialog {
        id: removeDiscs
        heading: root.pickedDiscs.length === 1 ? "Remove disc?" : "Remove discs?"
        message: root.pickedDiscs.length === 1 ? "This will remove 1 disc from this album. Are you sure?" : "This will remove " + root.pickedDiscs.length + " discs from this album. Are you sure?"
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: { Roon.muse("albumizerRemoveDiscs", { discs: root.pickedDiscs }); root.pickedDiscs = []; }
    }
    ConfirmDialog { id: sure; heading: "Are you sure?"; message: root.az.confirmSave || ""; confirmText: "Yes"; cancelText: "No"; onConfirmed: Roon.muse("albumizerSave", { confirmDuplicates: true }) }
    DDialog { id: tooMany; heading: "Warning"; StyledText { width: parent.width; text: "Please try this action with 150 or fewer albums at a time."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "text"; text: "OK"; onClicked: tooMany.close() } ] }
    // dialog_albumizer_confirm_fix_duplicates
    DDialog {
        id: fixDup
        heading: "Organize discs"
        StyledText { width: parent.width; text: "These tracks contain duplicate disc and track numbers, which Roon can try to fix automatically."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { width: parent.width; text: "Don't worry, you can re-arrange or revert later."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "text"; text: "Skip"; onClicked: fixDup.close() }, DButton { variant: "filled"; text: "Organize discs"; onClicked: { fixDup.close(); Roon.muse("albumizerOrganize"); } } ]
    }
    // dialog_albumizer_renumber_warning
    DDialog {
        id: renumberWarn
        heading: "Save without re-numbering?"
        readonly property string what: root.az.didReorderDiscs && root.az.didReorderTracks ? "these" : root.az.didReorderDiscs ? "discs" : root.az.didReorderTracks ? "tracks" : "these"
        StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
            text: "You've changed the order of " + (renumberWarn.what === "these" ? "these discs and tracks" : "these " + renumberWarn.what) + " without re-numbering them. If you save now, the current order will be lost. To save the current order, click \"Re-number and save\"" }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: renumberWarn.close() },
            DButton { variant: "text"; text: "Save"; onClicked: { renumberWarn.close(); Roon.muse("albumizerSave", { renumber: false }); } },
            DButton { variant: "filled"; text: "Re-number and save"; onClicked: { renumberWarn.close(); Roon.muse("albumizerSave", { renumber: true }); } }
        ]
    }
    // dialog_albumizer_merge_discs
    DDialog {
        id: merge
        property int to: 0
        readonly property int n: root.discs.filter(d => root.pickedDiscs.indexOf(d.mediaNumber) >= 0).reduce((a, d) => a + (d.trackCount || 0), 0)
        heading: "Merge discs"
        onAboutToShow: to = root.discs.length ? root.discs[0].mediaNumber : 0
        StyledText { text: merge.n === 1 ? "1 track will be merged into:" : merge.n + " tracks will be merged into:" }
        Repeater {
            model: root.discs
            delegate: DCheck { required property var modelData; width: parent.width; text: "Disc " + modelData.mediaNumber; checked: merge.to === modelData.mediaNumber; onToggled: merge.to = modelData.mediaNumber }
        }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: merge.close() },
                   DButton { variant: "filled"; text: "Merge discs"; onClicked: { merge.close(); Roon.muse("albumizerMergeDiscs", { discs: root.pickedDiscs, to: merge.to }); root.pickedDiscs = []; } } ]
    }
    // dialog_albumizer_move_tracks
    DDialog {
        id: move
        property int to: 0
        readonly property int newDisc: root.discs.reduce((a, d) => Math.max(a, d.mediaNumber), 0) + 1
        heading: "Move tracks"
        onAboutToShow: to = newDisc
        StyledText { text: root.pickedTracks.length === 1 ? "1 track will be moved:" : root.pickedTracks.length + " tracks will be moved:" }
        Repeater {
            model: root.discs
            delegate: DCheck { required property var modelData; width: parent.width; text: "Move to disc " + modelData.mediaNumber; checked: move.to === modelData.mediaNumber; onToggled: move.to = modelData.mediaNumber }
        }
        DCheck { width: parent.width; text: "Move tracks to new disc"; checked: move.to === move.newDisc; onToggled: move.to = move.newDisc }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: move.close() },
                   DButton { variant: "filled"; text: root.pickedTracks.length === 1 ? "Move 1 track" : "Move " + root.pickedTracks.length + " tracks"
                             onClicked: { move.close(); Roon.muse("albumizerMoveTracks", { tracks: root.pickedTracks, to: move.to }); root.pickedTracks = []; } } ]
    }
    // dialog_albumizer_find_missing_tracks
    DDialog {
        id: findMissing
        property var picked: []
        readonly property var fm: root.az.findMissing || ({})
        heading: "Find missing tracks"
        dialogWidth: 760
        bodySpacing: 2
        function begin() { picked = []; findText.text = ""; open(); }
        StyledText { width: parent.width; bottomPadding: Ui.spacingS; text: "Search tracks in your library by file name, artist, album, and track tags. This search can take a few seconds, so please be patient."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        DTextField { id: findText; width: parent.width; placeholder: "Search for tracks in your library"; onAccepted: Roon.muse("albumizerFindMissing", { text: text.trim() }) }
        StyledText { visible: !!findMissing.fm.loading; text: "Searching..."; color: Theme.onSurfaceVariant }
        StyledText { visible: !!findMissing.fm.countText; text: findMissing.fm.countText || ""; color: Theme.onSurfaceVariant; topPadding: Ui.spacingS }
        Row {
            visible: (findMissing.fm.results || []).length > 0
            width: parent.width
            leftPadding: 40
            Repeater { model: [["#", 0.1], ["Title", 0.4], ["Album", 0.25], ["Artist", 0.25]]; delegate: StyledText { required property var modelData; width: (findMissing.availableWidth - 40) * modelData[1]; text: modelData[0]; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant } }
        }
        Repeater {
            model: findMissing.fm.results || []
            delegate: ListRow {
                id: fr
                required property var modelData
                width: findMissing.availableWidth
                height: 44
                onClicked: findMissing.picked = root.togglePick(findMissing.picked, String(fr.modelData.track))
                DCheck { id: fck; width: 36; anchors.verticalCenter: parent.verticalCenter; checked: findMissing.picked.indexOf(String(fr.modelData.track)) >= 0; onToggled: findMissing.picked = root.togglePick(findMissing.picked, String(fr.modelData.track)) }
                Row {
                    anchors.left: fck.right; anchors.verticalCenter: parent.verticalCenter
                    readonly property real w: findMissing.availableWidth - 40
                    StyledText { width: parent.w * 0.1; text: fr.modelData.number || "" }
                    StyledText { width: parent.w * 0.4; text: fr.modelData.title || "" }
                    StyledText { width: parent.w * 0.25; text: fr.modelData.album || ""; color: Theme.onSurfaceVariant }
                    StyledText { width: parent.w * 0.25; text: fr.modelData.artist || ""; color: Theme.onSurfaceVariant }
                }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: findMissing.close() },
                   DButton { variant: "filled"; enabled: findMissing.picked.length > 0; text: findMissing.picked.length === 1 ? "Add 1 track to album" : "Add " + findMissing.picked.length + " tracks to album"
                             onClicked: { addTracks.tracks = findMissing.picked; findMissing.close(); addTracks.open(); } } ]
    }
    // dialog_albumizer_add_tracks
    DDialog {
        id: addTracks
        property var tracks: []
        property string where: "keep"     // "keep" | "<mediaNumber>" | "new"
        heading: "Add tracks"
        onAboutToShow: where = "keep"
        DCheck { width: parent.width; text: "Keep original disc numbers"; checked: addTracks.where === "keep"; onToggled: addTracks.where = "keep" }
        Repeater { model: root.discs; delegate: DCheck { required property var modelData; width: parent.width; text: "Add tracks to disc " + modelData.mediaNumber; checked: addTracks.where === String(modelData.mediaNumber); onToggled: addTracks.where = String(modelData.mediaNumber) } }
        Row {
            spacing: Ui.spacingS
            DCheck { width: 220; text: "Add tracks to new disc"; checked: addTracks.where === "new"; onToggled: addTracks.where = "new" }
            DTextField { id: newDiscNo; width: 64; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly; text: String(move.newDisc) }
        }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: addTracks.close() },
                   DButton { variant: "filled"; text: addTracks.tracks.length === 1 ? "Add 1 track" : "Add " + addTracks.tracks.length + " tracks"
                             onClicked: {
                                 const a = { tracks: addTracks.tracks };
                                 if (addTracks.where === "new") a.mediaNumber = parseInt(newDiscNo.text) || move.newDisc;
                                 else if (addTracks.where !== "keep") a.mediaNumber = parseInt(addTracks.where);
                                 Roon.muse("albumizerAddTracks", a);
                                 addTracks.close();
                             } } ]
    }
    // dialog_file_tags: the file's tags (GetExtendedTrackInfo, the track's file info sheet).
    DDialog {
        id: fileTags
        readonly property var tags: Roon.trackSheet && Roon.trackSheet.file ? Roon.trackSheet.file.fileTags || [] : []
        heading: "File tags"
        dialogWidth: 560
        bodySpacing: 2
        function begin(oid) { Roon.itemAction("track", oid, "fileInfo", {}); open(); }
        StyledText { visible: fileTags.tags.length === 0; text: "Loading..."; color: Theme.onSurfaceVariant }
        Repeater {
            model: fileTags.tags
            delegate: Row {
                required property var modelData
                width: parent.width
                StyledText { width: parent.width * 0.35; text: modelData.key; color: Theme.onSurfaceVariant }
                StyledText { width: parent.width * 0.65; text: modelData.value; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: fileTags.close() } ]
    }
    function hook(h) {
        if (h === "find") findMissing.begin(); else if (h === "add") { addTracks.tracks = ["1", "2"]; addTracks.open(); }
        else if (h === "merge") { pickedDiscs = discs.map(d => d.mediaNumber); merge.open(); } else if (h === "move" && cur.tracks) { pickedTracks = [cur.tracks[0].oid]; move.open(); }
        else if (h === "dup") fixDup.open(); else if (h === "renumber") renumberWarn.open(); else if (h === "tags" && cur.tracks) fileTags.begin(cur.tracks[0].oid);
    }
}
