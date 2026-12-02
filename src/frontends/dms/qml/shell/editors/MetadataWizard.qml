import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's win_metadata_wizard (correction.broo), the album editor's "Identify album": AutoFind ("Automatically detecting your
// album"), the manual search ("Manually search for your album") and the reorder step ("We found N different editions of This
// album", "Let's make sure everything is in order", files against the edition's tracks). Everything is the `identify` prop
// after identifyStart / identifySearch / identifyChoose / identifyEdition / identifyMoveFile / identifyAddRow / identifyEditRow;
// Save is identifySave, "Use basic File information" identifyRevertToTags.
DDialog {
    id: root
    readonly property var idf: Roon.identify || ({})
    readonly property string mode: idf.mode || ""
    property bool manual: false
    heading: "Identify album"
    dialogWidth: 760
    bodySpacing: Ui.spacingS
    function begin(oid) { manual = false; Roon.muse("identifyStart", { oid: oid }); open(); }
    onClosed: Roon.muse("identifyClear")
    readonly property bool searching: mode === "search" || (mode === "autofind" && manual)
    readonly property var editions: idf.editions || []
    readonly property var ed: editions[idf.selected || 0] || ({})
    function len(s) { s = Math.round(s || 0); return Math.floor(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + (s % 60); }
    component AlbumRow: ListRow {
        id: arow
        property var a
        width: parent ? parent.width : 0
        height: 56
        onClicked: Roon.muse("identifyChoose", { oid: arow.a.oid })
        CoverArt { id: ac; width: 40; height: 40; imageKey: arow.a.image || ""; requestSize: 80; anchors.verticalCenter: parent.verticalCenter }
        Row {
            anchors.left: ac.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            readonly property real w: width
            StyledText { width: parent.w * 0.35; text: arow.a.performedBy || "" }
            StyledText { width: parent.w * 0.5; text: arow.a.title || ""; font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.w * 0.15; text: arow.a.year || ""; color: Theme.onSurfaceVariant }
        }
    }

    // --- AutoFind -------------------------------------------------------------------------------
    Column {
        visible: root.mode === "autofind" && !root.manual
        width: parent.width
        spacing: Ui.spacingS
        StyledText { text: "Automatically detecting your album"; font.pixelSize: Ui.fontSizeXLarge }
        LoadingState { compact: true; visible: root.idf.status === "InProgress"; width: parent.width }
        StyledText { visible: root.idf.status === "Success"; text: "Please check if your album is below. If so, select it to continue."; color: Theme.onSurfaceVariant }
        StyledText { visible: !!(root.idf.error || (root.idf.status && root.idf.status !== "Success" && root.idf.status !== "InProgress")); text: "Error while trying to detect your album: " + (root.idf.error || root.idf.status || ""); color: Theme.error }
        Column {
            width: parent.width
            spacing: 2
            Repeater { model: root.idf.list || []; delegate: AlbumRow { required property var modelData; a: modelData } }
        }
        LinkText { text: "Manually search for album"; color: Theme.primary; onActivated: root.manual = true }
    }

    // --- Search ---------------------------------------------------------------------------------
    Column {
        visible: root.searching
        width: parent.width
        spacing: Ui.spacingS
        StyledText { text: "Manually search for your album"; font.pixelSize: Ui.fontSizeXLarge }
        StyledText { text: "Give us some clues to help find your album."; color: Theme.onSurfaceVariant }
        Row {
            width: parent.width
            spacing: Ui.spacingS
            DTextField { id: sArtist; width: (parent.width - sGo.width - Ui.spacingS * 2) / 2; label: "Artist"; text: root.idf.artistHint || ""; onAccepted: sGo.clicked() }
            DTextField { id: sAlbum; width: (parent.width - sGo.width - Ui.spacingS * 2) / 2; label: "Album"; text: root.idf.albumHint || ""; onAccepted: sGo.clicked() }
            DButton { id: sGo; anchors.verticalCenter: parent.verticalCenter; variant: "filled"; iconName: "search"; text: "Search"
                onClicked: { if (sArtist.text.trim() === "" && sAlbum.text.trim() === "") sErr.text = "Search for an album or artist."; else { sErr.text = ""; Roon.muse("identifySearch", { album: sAlbum.text.trim(), artist: sArtist.text.trim() }); } } }
        }
        Row {
            spacing: Ui.spacingS
            StyledText { text: "Use file tag info"; anchors.verticalCenter: parent.verticalCenter }
            DToggle { checked: !!root.idf.useFileTags; onToggled: on => Roon.muse("identifyUseFileTags", { on: on }) }
        }
        StyledText { id: sErr; visible: text !== ""; color: Theme.error }
        StyledText { visible: root.mode === "search" && root.idf.searchStatus === "NetworkError"; text: "Please check your network connection and try again."; color: Theme.error }
        EmptyState { compact: true; visible: root.mode === "search" && root.idf.searchStatus === "Success" && (root.idf.list || []).length === 0; width: parent.width; icon: "search_off"; text: "No results found." }
        Row {
            visible: root.mode === "search" && (root.idf.list || []).length > 0
            width: parent.width
            leftPadding: 40 + Ui.spacingM + Ui.spacingL
            readonly property real w: width - leftPadding - Ui.spacingL
            StyledText { width: parent.w * 0.35; text: "Artist"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            StyledText { width: parent.w * 0.5; text: "Album"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            StyledText { width: parent.w * 0.15; text: "Release year"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
        }
        Column {
            visible: root.mode === "search"
            width: parent.width
            spacing: 2
            Repeater { model: root.mode === "search" ? root.idf.list || [] : []; delegate: AlbumRow { required property var modelData; a: modelData } }
        }
    }

    // --- Reorder --------------------------------------------------------------------------------
    Column {
        visible: root.mode === "reorder"
        width: parent.width
        spacing: Ui.spacingS
        StyledText { text: root.idf.header || ""; font.pixelSize: Ui.fontSizeXLarge }
        Rectangle {
            width: parent.width
            height: edRow.implicitHeight + Ui.spacingM * 2
            radius: Theme.radius("m")
            color: Theme.surfaceContainerLow
            Row {
                id: edRow
                x: Ui.spacingL; y: Ui.spacingM
                width: parent.width - Ui.spacingL * 2
                spacing: Ui.spacingM
                Column {
                    width: parent.width - nav.width - Ui.spacingM
                    StyledText { width: parent.width; text: root.ed.releaseTitle || ""; font.weight: Ui.fontWeightMedium }
                    StyledText { width: parent.width; text: [root.ed.releaseDate, root.ed.labels].filter(x => !!x).join(" · "); color: Theme.onSurfaceVariant }
                    StyledText { width: parent.width; text: root.ed.format || "Other release"; color: Theme.onSurfaceVariant }
                }
                Row {
                    id: nav
                    anchors.verticalCenter: parent.verticalCenter
                    DIconButton { icon: "chevron_left"; tooltip: "Previous"; enabled: (root.idf.selected || 0) > 0; onClicked: Roon.muse("identifyEdition", { index: (root.idf.selected || 0) - 1 }) }
                    StyledText { anchors.verticalCenter: parent.verticalCenter; text: ((root.idf.selected || 0) + 1) + " of " + root.editions.length }
                    DIconButton { icon: "chevron_right"; tooltip: "Next"; enabled: (root.idf.selected || 0) < root.editions.length - 1; onClicked: Roon.muse("identifyEdition", { index: (root.idf.selected || 0) + 1 }) }
                }
            }
        }
        StyledText { text: "Let's make sure everything is in order"; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS }
        StyledText { text: "Match your files with the correct metadata track"; color: Theme.onSurfaceVariant }
        Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: root.idf.rows || []
                delegate: ListRow {
                    id: rr
                    required property var modelData
                    required property int index
                    readonly property var t: modelData.track
                    readonly property var f: modelData.file
                    width: parent.width
                    height: 56
                    interactive: false
                    first: index === 0
                    last: index === (root.idf.rows || []).length - 1
                    Row {
                        anchors.left: parent.left; anchors.right: moveBtns.left; anchors.verticalCenter: parent.verticalCenter
                        spacing: Ui.spacingS
                        readonly property real half: (width - Ui.spacingS) / 2
                        // The metadata track, or the typed fields of a row the user added.
                        Item {
                            width: parent.half; height: 40
                            StyledText { visible: !!rr.t; anchors.verticalCenter: parent.verticalCenter; width: parent.width
                                text: rr.t ? rr.t.mediaNumber + "-" + rr.t.trackNumber + "  " + rr.t.title + "  " + root.len(rr.t.length) : "" }
                            Row {
                                visible: !rr.t && !!rr.modelData.editable
                                spacing: Ui.spacingXS
                                DTextField { width: 52; placeholder: "Disc"; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: Roon.muse("identifyEditRow", { row: rr.index, mediaNumber: parseInt(text) || null }) }
                                DTextField { width: 52; placeholder: "Track"; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: Roon.muse("identifyEditRow", { row: rr.index, trackNumber: parseInt(text) || null }) }
                                DTextField { width: parent.parent.width - 112; placeholder: "Untitled"; label: "Title"; onAccepted: Roon.muse("identifyEditRow", { row: rr.index, title: text }) }
                            }
                        }
                        StyledText { width: parent.half; anchors.verticalCenter: parent.verticalCenter; color: rr.modelData.badLength ? Theme.error : Theme.onSurface
                            text: rr.f ? (rr.f.filename || rr.f.title || "") + "  " + root.len(rr.f.length) : "" }
                    }
                    Row {
                        id: moveBtns
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        DIconButton { icon: "arrow_upward"; tooltip: "Up"; buttonSize: 32; enabled: !!rr.f && rr.index > 0; onClicked: Roon.muse("identifyMoveFile", { from: rr.index, to: rr.index - 1 }) }
                        DIconButton { icon: "arrow_downward"; tooltip: "Down"; buttonSize: 32; enabled: !!rr.f && rr.index < (root.idf.rows || []).length - 1; onClicked: Roon.muse("identifyMoveFile", { from: rr.index, to: rr.index + 1 }) }
                    }
                }
            }
        }
        StyledText { width: parent.width; text: "If you have files on the right side that don't match with anything on the left side, adding a row can help you fix up the album."; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        DButton { variant: "text"; iconName: "add"; text: "Add row"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("identifyAddRow") }
        StyledText { visible: !!root.idf.mismatchText; width: parent.width; text: root.idf.mismatchText || ""; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { visible: root.idf.status === "SaveFailed"; text: "Error Saving changes. Please try again later."; color: Theme.error }
    }
    onIdfChanged: if (idf.saved) close()
    buttons: [
        DButton { visible: root.mode === "reorder" || root.searching; variant: "text"; text: "Back"; onClicked: { if (root.manual && root.mode === "autofind") root.manual = false; else Roon.muse("identifyBack"); } },
        DButton { visible: root.mode !== "reorder"; variant: "text"; text: "Use basic File information"; onClicked: { Roon.muse("identifyRevertToTags"); root.close(); } },
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { visible: root.mode === "reorder"; variant: "filled"; text: root.idf.saving ? "Saving" : "Save"; enabled: !root.idf.saving; onClicked: Roon.muse("identifySave") }
    ]
}
