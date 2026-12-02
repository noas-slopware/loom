import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's delete flow for tracks and albums, in ONE dialog that changes step (closing one popup
// to open the next would clear the pending list):
//   summary   the lines Roon counts ("N files will be deleted from your hard drive", ...), View
//             items, Permanently delete (off with nothing selected), Cancel
//   items     the checkbox list (setDeleteSelection {indexes}); rows Roon can't act on are greyed
//             with their reason
//   confirm   "Are you sure you want to delete these tracks?", the "cannot be undone" box, Yes / No
//   result    "Some tracks were not deleted" with each failure, from deleteResult
// A preview with no local files (counts.local == 0) is the streaming "Remove from library": one
// step, one button. Cancel, No and closing the dialog tell loomd to drop the list (clearDeletePreview).
DDialog {
    id: root
    readonly property var p: Roon.deletePreview || ({})
    readonly property var counts: p.counts || ({})
    readonly property var items: p.items || []
    readonly property bool streamingOnly: (counts.local || 0) === 0
    readonly property int selectedCount: items.filter(i => i.selected).length
    readonly property var selectable: items.filter(i => i.selectable)
    readonly property var result: Roon.deleteResult || ({})
    readonly property var failed: result.failed || []
    property string step: "summary"
    property bool understood: false
    property var kindsOk: ({})         // Roon's per-kind toggles in the confirm step (local, tidal, qobuz, kkbox)
    readonly property bool allUnderstood: understood && ["local", "tidal", "qobuz", "kkbox"].every(k => !(counts[k] > 0) || kindsOk[k] === true)
    property bool showError: false
    property bool sent: false          // Yes was pressed: the list is the Core's now, nothing to clear
    property bool waiting: false       // the answer (deleteResult) has not come yet
    readonly property var lines: {
        const s = p.summary;
        if (Array.isArray(s))
            return s;
        return s ? String(s).split("\n").filter(l => l.trim() !== "") : [];
    }

    function begin() {
        step = "summary";
        understood = false;
        kindsOk = {};
        showError = false;
        sent = false;
        waiting = false;
        open();
    }
    function esc(t) { return String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
    // "deleted" in red, as Roon prints it.
    function redDeleted(t) {
        return esc(t).replace(/\bdeleted\b/g, '<font color="' + Theme.error + '">deleted</font>');
    }
    function setSelection(indexes) { Roon.muse("setDeleteSelection", { indexes: indexes }); }
    function toggle(index) {
        const now = items.filter(i => i.selected).map(i => i.index);
        const at = now.indexOf(index);
        if (at >= 0) now.splice(at, 1); else now.push(index);
        setSelection(now);
    }
    function countLine(n, one, many) { return n === 1 ? one : n + " " + many; }
    function reasonText(r) {
        if (r.reason)
            return r.reason;
        return "Unknown error";
    }
    function cancel() { close(); }
    function confirmYes() {
        if (!allUnderstood) {
            showError = true;
            return;
        }
        sent = true;
        waiting = true;
        Roon.muse("confirmDelete");
        // The Core answers with deleteResult; a clean run just closes (below).
    }
    onClosed: { if (!sent) Roon.clearDeletePreview(); }
    onResultChanged: {
        if (!waiting)
            return;
        waiting = false;
        // (read the result itself: `failed` is a binding on it and may not have updated yet)
        if (((Roon.deleteResult && Roon.deleteResult.failed) || []).length > 0)
            step = "result";
        else
            close();
    }

    heading: step === "summary" ? (streamingOnly ? "Remove from library" : "Delete")
           : step === "items" ? "View items"
           : step === "confirm" ? "Are you sure you want to delete these tracks?"
           : "Some tracks were not deleted"
    dialogWidth: step === "items" ? 560 : 480
    closePolicy: step === "confirm" && waiting ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // --- summary --------------------------------------------------------------------------------
    StyledText {
        visible: root.step === "summary" && !!root.p.title
        width: parent.width
        text: root.p.title || ""
        color: Theme.onSurfaceVariant
        font.pixelSize: Ui.fontSizeLarge
        elide: Text.ElideRight
    }
    Column {
        visible: root.step === "summary"
        width: parent.width
        spacing: Ui.spacingS
        Repeater {
            model: root.step === "summary" ? root.lines : []
            delegate: StyledText {
                required property string modelData
                width: parent.width
                textFormat: Text.RichText
                text: root.redDeleted(modelData)
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Ui.fontSizeLarge
            }
        }
        StyledText {
            visible: root.lines.length === 0
            width: parent.width
            text: "No items selected. View items to view unselected items."
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        DButton {
            visible: root.items.length > 0
            variant: "text"
            text: "View items"
            iconName: "checklist"
            buttonHeight: Ui.buttonHeightXS
            onClicked: root.step = "items"
        }
    }

    // --- items ----------------------------------------------------------------------------------
    Row {
        visible: root.step === "items"
        width: parent.width
        spacing: Ui.spacingS
        StyledText {
            width: parent.width - allBtn.width - noneBtn.width - Ui.spacingS * 2
            anchors.verticalCenter: parent.verticalCenter
            text: root.selectedCount === 1 ? "1 item selected" : root.selectedCount + " items selected"
            font.weight: Ui.fontWeightMedium
        }
        DButton { id: allBtn; variant: "text"; text: "Select all"; buttonHeight: Ui.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; onClicked: root.setSelection(root.selectable.map(i => i.index)) }
        DButton { id: noneBtn; variant: "text"; text: "Deselect all"; buttonHeight: Ui.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; onClicked: root.setSelection([]) }
    }
    // win_delete_view_items columns: Title, Artist, Source. The header uses the rows' column geometry
    // (check box 40, text columns, file button 40, source 70 + 8 margin), so the labels sit over their values.
    Item {
        visible: root.step === "items"
        width: parent.width
        height: hdrTitle.implicitHeight
        readonly property real cw: width - Ui.spacingL * 2 - 40 - 40 - Ui.spacingS - 70
        StyledText { id: hdrTitle; x: Ui.spacingL + 40; width: (parent.cw - Ui.spacingS) * 0.55; text: "Title"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
        StyledText { x: Ui.spacingL + 40 + (parent.cw - Ui.spacingS) * 0.55 + Ui.spacingS; width: (parent.cw - Ui.spacingS) * 0.45; text: "Artist"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
        StyledText { x: parent.width - Ui.spacingL - Ui.spacingS - 70; width: 70; text: "Source"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
    }
    Column {
        visible: root.step === "items"
        width: parent.width
        spacing: 2
        Repeater {
            model: root.step === "items" ? root.items : []
            delegate: ListRow {
                id: ir
                required property var modelData
                required property int index
                width: parent.width
                height: 60
                first: index === 0
                last: index === root.items.length - 1
                interactive: !!modelData.selectable
                restColor: Theme.surfaceContainerLow
                onClicked: root.toggle(modelData.index)
                DCheck {
                    id: ck
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    enabled: !!ir.modelData.selectable
                    checked: !!ir.modelData.selected
                    onToggled: root.toggle(ir.modelData.index)
                }
                // The file icon of a track row opens its file info (itemAction fileInfo).
                DIconButton {
                    id: fileBtn
                    visible: !!ir.modelData.trackOid
                    anchors.right: srcText.left
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "description"
                    tooltip: "File info"
                    onClicked: Roon.muse("itemAction", { kind: "track", oids: [ir.modelData.trackOid], action: "fileInfo" })
                }
                StyledText {
                    id: srcText
                    anchors.right: parent.right
                    anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    width: 70
                    text: ir.modelData.source || ""
                    color: Theme.onSurfaceVariant
                    opacity: ir.modelData.selectable ? 1 : 0.5
                }
                Column {
                    anchors.left: ck.right
                    anchors.right: fileBtn.left
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: ir.modelData.selectable ? 1 : 0.5
                    Row {
                        width: parent.width
                        spacing: Ui.spacingS
                        StyledText { width: (parent.width - Ui.spacingS) * 0.55; text: ir.modelData.title || "" }
                        StyledText { width: (parent.width - Ui.spacingS) * 0.45; text: ir.modelData.artist || ""; color: Theme.onSurfaceVariant }
                    }
                    StyledText { width: parent.width; visible: !!ir.modelData.kindLabel; text: ir.modelData.kindLabel || ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    StyledText {
                        width: parent.width
                        text: ir.modelData.selectable ? (ir.modelData.album || "") : [ir.modelData.reason, ir.modelData.album].filter(x => !!x).join(" · ")
                        color: ir.modelData.selectable ? Theme.onSurfaceVariant : Theme.error
                        font.pixelSize: Ui.fontSizeSmall
                    }
                }
            }
        }
    }

    // --- confirm --------------------------------------------------------------------------------
    Column {
        visible: root.step === "confirm"
        width: parent.width
        spacing: Ui.spacingS
        Repeater {
            model: root.step === "confirm" ? [
                { k: "local", n: root.counts.local || 0, one: "1 local file", many: "local files", tail: "These files will be Permanently deleted from your hard drive." },
                { k: "tidal", n: root.counts.tidal || 0, one: "1 TIDAL track", many: "TIDAL tracks", tail: "These tracks will be removed from your TIDAL favorites." },
                { k: "qobuz", n: root.counts.qobuz || 0, one: "1 Qobuz track", many: "Qobuz tracks", tail: "These tracks will be removed from your Qobuz favorites." },
                { k: "kkbox", n: root.counts.kkbox || 0, one: "1 KKBOX track", many: "KKBOX tracks", tail: "These tracks will be removed from your Qobuz favorites." }
            ] : []
            delegate: Column {
                required property var modelData
                visible: modelData.n > 0
                width: parent.width
                // One toggle per kind, as Roon's confirm_delete sections.
                DCheck {
                    width: parent.width
                    text: root.countLine(modelData.n, modelData.one, modelData.many)
                    checked: root.kindsOk[modelData.k] === true
                    enabled: !root.waiting
                    onToggled: on => { const o = Object.assign({}, root.kindsOk); o[modelData.k] = on; root.kindsOk = o; }
                }
                StyledText { width: parent.width; leftPadding: 40; text: modelData.tail; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
        }
        DCheck {
            width: parent.width
            text: "This action cannot be undone."
            checked: root.understood
            enabled: !root.waiting
            onToggled: on => { root.understood = on; }
        }
        StyledText {
            visible: root.showError && !root.allUnderstood
            width: parent.width
            text: "Please confirm that you understand this action."
            color: Theme.error
        }
    }

    // --- result ---------------------------------------------------------------------------------
    Column {
        visible: root.step === "result"
        width: parent.width
        spacing: 2
        // Roon's win_delete_results: iTunes-only tracks first, then the sentence and the table.
        StyledText { visible: !!root.result.itunes; width: parent.width; text: root.result.itunes ? root.result.itunes.text || "" : ""; font.weight: Ui.fontWeightMedium; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { visible: !!root.result.itunes; width: parent.width; text: root.result.itunes ? root.result.itunes.hint || "" : ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone; bottomPadding: Ui.spacingS }
        StyledText { visible: root.failed.length > 0 && !!root.result.text; width: parent.width; text: root.result.text || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone; bottomPadding: Ui.spacingS }
        Row {
            visible: root.failed.length > 0
            width: parent.width
            Repeater {
                model: root.result.columns || ["Track name", "Artist", "Error"]
                delegate: StyledText { required property string modelData; width: parent.width / 3; text: modelData; font.weight: Ui.fontWeightMedium; leftPadding: Ui.spacingL }
            }
        }
        Repeater {
            model: root.step === "result" ? root.failed : []
            delegate: ListRow {
                required property var modelData
                required property int index
                width: parent.width
                height: 48
                interactive: false
                first: index === 0
                last: index === root.failed.length - 1
                restColor: Theme.surfaceContainerLow
                Row {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width / 3; text: modelData.title || "" }
                    StyledText { width: parent.width / 3; text: modelData.artist || ""; color: Theme.onSurfaceVariant }
                    StyledText { width: parent.width / 3; text: root.reasonText(modelData); color: Theme.error }
                }
            }
        }
    }

    buttons: [
        DButton {
            visible: root.step === "summary"
            variant: "text"
            text: "Cancel"
            onClicked: root.cancel()
        },
        DButton {
            visible: root.step === "summary" && !root.streamingOnly
            variant: "filled"
            text: "Permanently delete"
            enabled: (root.p.count || 0) > 0
            onClicked: root.step = "confirm"
        },
        DButton {
            visible: root.step === "summary" && root.streamingOnly
            variant: "filled"
            text: "Remove"
            onClicked: { root.sent = true; Roon.confirmRemoveFromLibrary(); root.close(); }
        },
        DButton { visible: root.step === "items"; variant: "text"; text: "Close"; onClicked: root.step = "summary" },
        DButton { visible: root.step === "confirm"; variant: "text"; text: "No"; enabled: !root.waiting; onClicked: root.cancel() },
        DButton { visible: root.step === "confirm"; variant: "filled"; text: "Yes"; enabled: !root.waiting; onClicked: root.confirmYes() },
        DButton { visible: root.step === "result"; variant: "filled"; text: root.result.okLabel || "Ok"; onClicked: root.close() }
    ]
}
