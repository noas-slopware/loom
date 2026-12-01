import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's delete flow in one dialog that changes step, so nothing closes between the steps and
// loomd's pending list survives until the end:
//   summary  Roon.deletePreview.summary lines ("deleted" in red), View items, Permanently delete, Cancel
//   items    a checkbox per item (greyed with the reason when it can't be deleted), Select all /
//            Deselect all, sends setDeleteSelection {indexes}
//   confirm  "Are you sure you want to delete these tracks?" with the "This action cannot be undone."
//            box, Yes / No -> confirmDelete
//   result   "Some tracks were not deleted" with the rows of Roon.deleteResult.failed, OK
// Streaming-only previews (counts.local == 0) keep "Remove from library": Cancel / Remove.
// Cancel or close anywhere before confirming is clearDeletePreview.
Kirigami.Dialog {
    id: root
    property string step: "summary"       // summary | items | confirm | result
    property bool understood: false
    property bool warn: false
    property bool busy: false             // confirmDelete sent, waiting for the result
    property bool awaitingResult: false   // only a result we asked for opens the result step (a stale one in a snapshot must not)
    readonly property var dp: Roon.deletePreview || ({})
    readonly property var counts: dp.counts || ({})
    readonly property var items: dp.items || []
    readonly property bool removeOnly: Number(counts.local || 0) === 0
    readonly property var dr: Roon.deleteResult || ({})
    readonly property var failed: dr.failed || []
    readonly property int selectedCount: items.filter(i => i.selected).length
    readonly property int selectableCount: items.filter(i => i.selectable).length

    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    closePolicy: Controls.Popup.CloseOnEscape

    title: step === "items" ? "Select items"
         : step === "confirm" ? "Are you sure you want to delete these tracks?"
         : step === "result" ? "Some tracks were not deleted"
         : root.removeOnly ? "Remove from library" : "Delete"

    function begin() {
        step = "summary";
        understood = false;
        warn = false;
        busy = false;
        awaitingResult = false;
        open();
    }
    function cancel() {
        if (step !== "result")
            Roon.clearDeletePreview();
        close();
    }
    function sendSelection(indexes) { Roon.muse("setDeleteSelection", { indexes: indexes }); }

    // loomd answers previewDelete with deletePreview {open: true}; later diffs (the selection
    // changed) arrive on the same prop and must not restart the flow.
    Connections {
        target: Roon
        function onDeletePreviewChanged() {
            const pv = Roon.deletePreview || ({});
            const o = !!pv.open;
            if (o && !root.opened && root.step !== "result")
                root.begin();
            else if (!o && root.opened && root.step !== "result" && !root.busy)
                root.close();
        }
        function onDeleteResultChanged() {
            if (!root.awaitingResult)
                return;
            root.awaitingResult = false;
            const dr = Roon.deleteResult || ({});
            const f = dr.failed || [];
            root.busy = false;
            if (f.length > 0) {
                root.step = "result";
                if (!root.opened) root.open();
            } else if (root.opened) {
                root.close();
            }
        }
    }
    function dismissed() {
        // Dismissed by Escape or the window: same as Cancel.
        if (step !== "result" && !busy && !!dp.open)
            Roon.clearDeletePreview();
        busy = false;
        step = "summary";   // so the next previewDelete starts a fresh flow
    }
    onClosed: root.dismissed()

    Kirigami.Action { id: aClose; text: "Close"; icon.name: "dialog-close"; onTriggered: root.step = "summary" }
    Kirigami.Action { id: aNo; text: "No"; icon.name: "dialog-cancel"; onTriggered: root.cancel() }
    Kirigami.Action {
        id: aYes
        text: "Yes"
        icon.name: "edit-delete"
        onTriggered: {
            if (!root.understood) { root.warn = true; return; }
            root.busy = true;
            root.awaitingResult = true;
            Roon.muse("confirmDelete");
        }
    }
    Kirigami.Action { id: aOk; text: "OK"; icon.name: "dialog-ok"; onTriggered: root.close() }
    Kirigami.Action { id: aCancel; text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.cancel() }
    Kirigami.Action {
        id: aDelete
        text: root.removeOnly ? "Remove" : "Permanently delete"
        icon.name: "edit-delete"
        enabled: Number(root.dp.count || 0) > 0
        onTriggered: {
            if (root.removeOnly) {
                root.busy = true;
                root.awaitingResult = true;
                Roon.muse("confirmDelete");
            } else {
                root.understood = false;
                root.warn = false;
                root.step = "confirm";
            }
        }
    }
    customFooterActions: step === "items" ? [aClose] : step === "confirm" ? [aNo, aYes] : step === "result" ? [aOk] : [aCancel, aDelete]

    ColumnLayout {
        spacing: 0

        // ---- summary
        ColumnLayout {
            visible: root.step === "summary"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                visible: !!root.dp.title
                text: root.dp.title || ""
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Repeater {
                model: String(root.dp.summary || "").split("\n").filter(l => l.trim() !== "")
                delegate: Controls.Label {
                    required property string modelData
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    // "deleted" is red, like Roon's own dialog.
                    text: modelData.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                          .replace(/\bdeleted\b/, "<font color=\"" + Kirigami.Theme.negativeTextColor + "\">deleted</font>")
                }
            }
            Controls.Button {
                text: "View items"
                flat: true
                icon.name: "view-list-details"
                onClicked: root.step = "items"
            }
        }

        // ---- items
        ColumnLayout {
            visible: root.step === "items"
            Layout.fillWidth: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    text: root.selectedCount + (root.selectedCount === 1 ? " item selected" : " items selected")
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Button {
                    text: "Select all"
                    flat: true
                    enabled: root.selectedCount < root.selectableCount
                    onClicked: root.sendSelection(root.items.filter(i => i.selectable).map(i => i.index))
                }
                Controls.Button {
                    text: "Deselect all"
                    flat: true
                    enabled: root.selectedCount > 0
                    onClicked: root.sendSelection([])
                }
            }
            Kirigami.Separator { Layout.fillWidth: true }
            ListView {
                id: itemList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, Kirigami.Units.gridUnit * 20)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.items
                Controls.ScrollBar.vertical: Controls.ScrollBar {}
                delegate: Controls.CheckDelegate {
                    id: it
                    required property var modelData
                    width: ListView.view.width
                    enabled: !!modelData.selectable
                    checked: !!modelData.selected
                    onToggled: {
                        const on = root.items.filter(i => i.selectable && (i.index === it.modelData.index ? checked : i.selected)).map(i => i.index);
                        root.sendSelection(on);
                    }
                    contentItem: ColumnLayout {
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: it.modelData.title || ""
                            elide: Text.ElideRight
                            opacity: it.enabled ? 1 : 0.6
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: it.modelData.selectable ? (it.modelData.album || "") : (it.modelData.reason || "Can't be deleted")
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: it.modelData.selectable ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.neutralTextColor
                        }
                    }
                }
            }
        }

        // ---- confirm
        ColumnLayout {
            visible: root.step === "confirm"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                visible: Number(root.counts.local || 0) > 0
                wrapMode: Text.Wrap
                text: Number(root.counts.local) + (Number(root.counts.local) === 1 ? " local file" : " local files") + ": These files will be permanently deleted from your hard drive."
            }
            Repeater {
                model: [["tidal", "TIDAL"], ["qobuz", "Qobuz"], ["kkbox", "KKBOX"]].filter(s => Number(root.counts[s[0]] || 0) > 0)
                delegate: Controls.Label {
                    required property var modelData
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: Number(root.counts[modelData[0]]) + " " + modelData[1] + (Number(root.counts[modelData[0]]) === 1 ? " track" : " tracks") + ": These tracks will be removed from your " + modelData[1] + " favorites."
                }
            }
            Controls.CheckBox {
                id: sure
                text: "This action cannot be undone."
                checked: root.understood
                onToggled: { root.understood = checked; root.warn = false; }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.warn && !root.understood
                text: "Please confirm that you understand this action."
                color: Kirigami.Theme.negativeTextColor
                wrapMode: Text.Wrap
            }
        }

        // ---- result
        ColumnLayout {
            visible: root.step === "result"
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: root.failed
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    hoverEnabled: false
                    down: false
                    contentItem: ColumnLayout {
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: modelData.title || ""; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: modelData.reason || modelData.status || "Unknown error"
                            font: Ui.smallFont
                            color: Kirigami.Theme.negativeTextColor
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
