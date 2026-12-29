import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's win_metadata_wizard (correction.broo), the album editor's "Identify album": AutoFind ("Automatically detecting your
// album"), the manual search ("Manually search for your album") and the reorder step ("We found N different editions of This
// album", "Let's make sure everything is in order", files against the edition's tracks). Everything is the `identify` prop
// after identifyStart / identifySearch / identifyChoose / identifyEdition / identifyMoveFile / identifyAddRow / identifyEditRow;
// Save is identifySave, "Use basic File information" identifyRevertToTags.
LoomDialog {
    id: root
    readonly property var idf: Roon.identify || ({})
    readonly property string mode: idf.mode || ""
    property bool manual: false
    heading: "Identify album"
    dialogWidth: 760
    bodySpacing: Style.spacingS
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
            anchors.left: ac.right; anchors.leftMargin: Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            readonly property real w: width
            LineText { width: parent.w * 0.35; text: arow.a.performedBy || "" }
            LineText { width: parent.w * 0.5; text: arow.a.title || ""; font.weight: Style.fontWeightMedium }
            LineText { width: parent.w * 0.15; text: arow.a.year || ""; color: Style.onSurfaceVariant }
        }
    }

    // --- AutoFind -------------------------------------------------------------------------------
    Column {
        visible: root.mode === "autofind" && !root.manual
        width: parent.width
        spacing: Style.spacingS
        LineText { width: parent.width; text: "Automatically detecting your album"; font.pixelSize: Style.fontSizeXLarge; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LoadingState { compact: true; visible: root.idf.status === "InProgress"; width: parent.width }
        LineText { width: parent.width; visible: root.idf.status === "Success"; text: "Please check if your album is below. If so, select it to continue."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LineText { width: parent.width; visible: !!(root.idf.error || (root.idf.status && root.idf.status !== "Success" && root.idf.status !== "InProgress")); text: "Error while trying to detect your album: " + (root.idf.error || root.idf.status || ""); color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Column {
            width: parent.width
            spacing: 2
            Repeater { model: root.idf.list || []; delegate: AlbumRow { required property var modelData; a: modelData } }
        }
        LinkText { text: "Manually search for album"; color: Style.primary; onActivated: root.manual = true }
    }

    // --- Search ---------------------------------------------------------------------------------
    Column {
        visible: root.searching
        width: parent.width
        spacing: Style.spacingS
        LineText { width: parent.width; text: "Manually search for your album"; font.pixelSize: Style.fontSizeXLarge; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LineText { width: parent.width; text: "Give us some clues to help find your album."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Row {
            width: parent.width
            spacing: Style.spacingS
            LoomTextField { id: sArtist; width: (parent.width - sGo.width - Style.spacingS * 2) / 2; labelText: "Artist"; text: root.idf.artistHint || ""; onAccepted: sGo.clicked() }
            LoomTextField { id: sAlbum; width: (parent.width - sGo.width - Style.spacingS * 2) / 2; labelText: "Album"; text: root.idf.albumHint || ""; onAccepted: sGo.clicked() }
            LoomButton { id: sGo; anchors.verticalCenter: parent.verticalCenter; variant: "filled"; iconName: "search"; text: "Search"
                onClicked: { if (sArtist.text.trim() === "" && sAlbum.text.trim() === "") sErr.text = "Search for an album or artist."; else { sErr.text = ""; Roon.muse("identifySearch", { album: sAlbum.text.trim(), artist: sArtist.text.trim() }); } } }
        }
        Row {
            spacing: Style.spacingS
            LineText { text: "Use file tag info"; anchors.verticalCenter: parent.verticalCenter }
            DToggle { checked: !!root.idf.useFileTags; onToggled: on => Roon.muse("identifyUseFileTags", { on: on }) }
        }
        LineText { id: sErr; width: parent.width; visible: text !== ""; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LineText { width: parent.width; visible: root.mode === "search" && root.idf.searchStatus === "NetworkError"; text: "Please check your network connection and try again."; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        EmptyState { compact: true; visible: root.mode === "search" && root.idf.searchStatus === "Success" && (root.idf.list || []).length === 0; width: parent.width; icon: "search_off"; text: "No results found." }
        Row {
            visible: root.mode === "search" && (root.idf.list || []).length > 0
            width: parent.width
            leftPadding: 40 + Style.spacingM + Style.spacingL
            readonly property real w: width - leftPadding - Style.spacingL
            LineText { width: parent.w * 0.35; text: "Artist"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            LineText { width: parent.w * 0.5; text: "Album"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            LineText { width: parent.w * 0.15; text: "Release year"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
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
        spacing: Style.spacingS
        LineText { text: root.idf.header || ""; font.pixelSize: Style.fontSizeXLarge }
        Rectangle {
            width: parent.width
            height: edRow.implicitHeight + Style.spacingM * 2
            radius: Style.cornerRadiusM
            color: Style.hostChipSurface
            Row {
                id: edRow
                x: Style.spacingL; y: Style.spacingM
                width: parent.width - Style.spacingL * 2
                spacing: Style.spacingM
                Column {
                    width: parent.width - nav.width - Style.spacingM
                    LineText { width: parent.width; text: root.ed.releaseTitle || ""; font.weight: Style.fontWeightMedium }
                    LineText { width: parent.width; text: [root.ed.releaseDate, root.ed.labels].filter(x => !!x).join(" · "); color: Style.onSurfaceVariant }
                    LineText { width: parent.width; text: root.ed.format || "Other release"; color: Style.onSurfaceVariant }
                }
                Row {
                    id: nav
                    anchors.verticalCenter: parent.verticalCenter
                    LoomIconButton { iconName: "chevron_left"; tooltipText: "Previous"; enabled: (root.idf.selected || 0) > 0; onClicked: Roon.muse("identifyEdition", { index: (root.idf.selected || 0) - 1 }) }
                    LineText { anchors.verticalCenter: parent.verticalCenter; text: ((root.idf.selected || 0) + 1) + " of " + root.editions.length }
                    LoomIconButton { iconName: "chevron_right"; tooltipText: "Next"; enabled: (root.idf.selected || 0) < root.editions.length - 1; onClicked: Roon.muse("identifyEdition", { index: (root.idf.selected || 0) + 1 }) }
                }
            }
        }
        LineText { width: parent.width; text: "Let's make sure everything is in order"; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LineText { width: parent.width; text: "Match your files with the correct metadata track"; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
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
                        spacing: Style.spacingS
                        readonly property real half: (width - Style.spacingS) / 2
                        // The metadata track, or the typed fields of a row the user added.
                        Item {
                            width: parent.half; height: 40
                            LineText { visible: !!rr.t; anchors.verticalCenter: parent.verticalCenter; width: parent.width
                                text: rr.t ? rr.t.mediaNumber + "-" + rr.t.trackNumber + "  " + rr.t.title + "  " + root.len(rr.t.length) : "" }
                            Row {
                                visible: !rr.t && !!rr.modelData.editable
                                spacing: Style.spacingXS
                                LoomTextField { width: 76; placeholderText: "Disc"; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: Roon.muse("identifyEditRow", { row: rr.index, mediaNumber: parseInt(text) || null }) }
                                LoomTextField { width: 76; placeholderText: "Track"; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: Roon.muse("identifyEditRow", { row: rr.index, trackNumber: parseInt(text) || null }) }
                                LoomTextField { width: parent.parent.width - 160; placeholderText: "Untitled"; labelText: "Title"; onAccepted: Roon.muse("identifyEditRow", { row: rr.index, title: text }) }
                            }
                        }
                        LineText { width: parent.half; anchors.verticalCenter: parent.verticalCenter; color: rr.modelData.badLength ? Style.error : Style.onSurface
                            text: rr.f ? (rr.f.filename || rr.f.title || "") + "  " + root.len(rr.f.length) : "" }
                    }
                    Row {
                        id: moveBtns
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        LoomIconButton { iconName: "arrow_upward"; tooltipText: "Up"; buttonSize: 32; enabled: !!rr.f && rr.index > 0; onClicked: Roon.muse("identifyMoveFile", { from: rr.index, to: rr.index - 1 }) }
                        LoomIconButton { iconName: "arrow_downward"; tooltipText: "Down"; buttonSize: 32; enabled: !!rr.f && rr.index < (root.idf.rows || []).length - 1; onClicked: Roon.muse("identifyMoveFile", { from: rr.index, to: rr.index + 1 }) }
                    }
                }
            }
        }
        LineText { width: parent.width; text: "If you have files on the right side that don't match with anything on the left side, adding a row can help you fix up the album."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LoomButton { variant: "text"; iconName: "add"; text: "Add row"; buttonHeight: Style.buttonHeightXS; onClicked: Roon.muse("identifyAddRow") }
        LineText { visible: !!root.idf.mismatchText; width: parent.width; text: root.idf.mismatchText || ""; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LineText { visible: root.idf.status === "SaveFailed"; text: "Error Saving changes. Please try again later."; color: Style.error }
    }
    onIdfChanged: if (idf.saved) close()
    buttons: [
        LoomButton { visible: root.mode === "reorder" || root.searching; variant: "text"; text: "Back"; onClicked: { if (root.manual && root.mode === "autofind") root.manual = false; else Roon.muse("identifyBack"); } },
        LoomButton { visible: root.mode !== "reorder"; variant: "text"; text: "Use basic File information"; onClicked: { Roon.muse("identifyRevertToTags"); root.close(); } },
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { visible: root.mode === "reorder"; variant: "filled"; text: root.idf.saving ? "Saving" : "Save"; enabled: !root.idf.saving; onClicked: Roon.muse("identifySave") }
    ]
}
