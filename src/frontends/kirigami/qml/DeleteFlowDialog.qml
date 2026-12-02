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
SheetDialog {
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

    preferredWidth: Kirigami.Units.gridUnit * 34
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    closePolicy: Controls.Popup.CloseOnEscape

    title: step === "items" ? (root.selectedCount === 1 ? "1 item selected" : root.selectedCount + " items selected")
         : step === "confirm" ? "Are you sure you want to delete these tracks?"
         : step === "result" ? (root.dr.title || "Some tracks were not deleted")
         : root.removeOnly ? "Remove from library" : "Delete"
    // Roon's confirm: one section per kind, each with its own tick, plus the master line (dialog_confirm_delete).
    property var kindTicks: ({})
    readonly property var kinds: [
        { id: "local", one: "1 local file", many: " local files", text: "These files will be Permanently deleted from your hard drive." },
        { id: "tidal", one: "1 TIDAL track", many: " TIDAL tracks", text: "These tracks will be removed from your TIDAL favorites." },
        { id: "qobuz", one: "1 Qobuz track", many: " Qobuz tracks", text: "These tracks will be removed from your Qobuz favorites." },
        // Roon's own text for KKBOX names Qobuz (edit.broo:746); kept as Roon has it.
        { id: "kkbox", one: "1 KKBOX track", many: " KKBOX tracks", text: "These tracks will be removed from your Qobuz favorites." }
    ].filter(k => Number(counts[k.id] || 0) > 0)
    readonly property bool allTicked: understood && kinds.every(k => !!kindTicks[k.id])
    // The source column of "View items": DeleteAction 3/4/5 are the services, the rest are files.
    function sourceOf(action) { return action === 3 ? "TIDAL" : action === 4 ? "Qobuz" : action === 5 ? "KKBOX" : "Local"; }
    // Screenshot hook (through ContextMenuSheet.shotDelete): open the flow at a step with what the snapshot has.
    // It asks loomd (the mock) for a preview like the menu's "Delete..." does, then goes to the step.
    property string shotStep: ""
    function shot(s) { shotStep = s || "summary"; Roon.muse("previewDelete", { kind: "album", oid: "13863" }); }
    function afterShotOpen() {
        const s = shotStep;
        shotStep = "";
        if (s === "result") { awaitingResult = true; Roon.muse("confirmDelete"); }
        else if (s !== "") step = s;
    }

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
            if (o && !root.opened && root.step !== "result") {
                root.begin();
                if (root.shotStep !== "") root.afterShotOpen();
            }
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
            if (f.length > 0 || (dr.itunes && Number(dr.itunes.count) > 0)) {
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
            if (!root.allTicked) { root.warn = true; return; }
            root.busy = true;
            root.awaitingResult = true;
            Roon.muse("confirmDelete");
        }
    }
    Kirigami.Action { id: aOk; text: root.dr.okLabel || "Ok"; icon.name: "dialog-ok"; onTriggered: root.close() }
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
                root.kindTicks = ({});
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
            // Roon's header: a checkbox that selects all / deselects all, then the columns Title, Artist, Source.
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.largeSpacing
                Controls.CheckBox {
                    tristate: true
                    checkState: root.selectedCount === 0 ? Qt.Unchecked : root.selectedCount < root.selectableCount ? Qt.PartiallyChecked : Qt.Checked
                    nextCheckState: () => root.selectedCount < root.selectableCount ? Qt.Checked : Qt.Unchecked
                    onClicked: root.sendSelection(root.selectedCount < root.selectableCount ? root.items.filter(i => i.selectable).map(i => i.index) : [])
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: root.selectedCount < root.selectableCount ? "Select all" : "Deselect all"
                }
                Controls.Label { Layout.fillWidth: true; text: "Title"; font.weight: Font.DemiBold }
                Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6; visible: !root.sheet; text: "Artist"; font.weight: Font.DemiBold }
                Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 4; text: "Source"; font.weight: Font.DemiBold }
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
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label {
                                Layout.fillWidth: true
                                // Roon's rows: the track (or the album when the row has no track) and its kind.
                                text: it.modelData.title ? it.modelData.title + " " + (it.modelData.kindLabel || "(Track)") : (it.modelData.album || "") + " " + (it.modelData.kindLabel || "(Album)")
                                elide: Text.ElideRight
                                opacity: it.enabled ? 1 : 0.6
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: it.modelData.selectable ? (it.modelData.title ? it.modelData.album || "" : "") : (it.modelData.reason || "")
                                elide: Text.ElideRight
                                font: Ui.smallFont
                                color: it.modelData.selectable ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.neutralTextColor
                            }
                        }
                        Controls.Label {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                            visible: !root.sheet
                            text: it.modelData.artist || ""
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                        }
                        Controls.Label {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                            text: it.modelData.source || root.sourceOf(Number(it.modelData.action))
                            color: Kirigami.Theme.disabledTextColor
                        }
                        // Roon: a tap on the file icon opens dialog_extended_track_info (itemAction fileInfo on the row's track).
                        Controls.ToolButton {
                            visible: !!it.modelData.trackOid
                            icon.name: "documentinfo"
                            text: "File info"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: { Roon.itemMenu("track", String(it.modelData.trackOid), {}); Roon.itemAction("track", String(it.modelData.trackOid), "fileInfo", {}); }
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
            Controls.CheckBox {
                id: sure
                Layout.fillWidth: true
                text: "This action cannot be undone."
                font.weight: Font.DemiBold
                checked: root.understood
                onToggled: { root.understood = checked; root.warn = false; }
            }
            Repeater {
                model: root.kinds
                delegate: Controls.CheckBox {
                    id: kc
                    required property var modelData
                    Layout.fillWidth: true
                    readonly property int n: Number(root.counts[modelData.id] || 0)
                    checked: !!root.kindTicks[modelData.id]
                    onToggled: { const t = Object.assign({}, root.kindTicks); t[kc.modelData.id] = checked; root.kindTicks = t; root.warn = false; }
                    contentItem: ColumnLayout {
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            leftPadding: kc.indicator.width + kc.spacing
                            text: kc.n === 1 ? kc.modelData.one : kc.n + kc.modelData.many
                            font.weight: Font.DemiBold
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            leftPadding: kc.indicator.width + kc.spacing
                            text: kc.modelData.text
                            wrapMode: Text.Wrap
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.warn && !root.allTicked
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
            // Roon's win_delete_results: the iTunes block, the sentence, then the table Track name / Artist / Error.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: !!root.dr.itunes && Number(root.dr.itunes.count) > 0
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: root.dr.itunes ? root.dr.itunes.text || "" : ""; font.weight: Font.DemiBold }
                Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: root.dr.itunes ? root.dr.itunes.hint || "" : "" }
                Repeater {
                    model: root.dr.itunes ? root.dr.itunes.tracks || [] : []
                    delegate: Controls.Label {
                        required property var modelData
                        Layout.fillWidth: true
                        text: (root.dr.itunes.link || "iTunes track") + ": " + (modelData.title || modelData.name || "")
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: root.failed.length > 0 && !!root.dr.text
                text: root.dr.text || ""
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                visible: root.failed.length > 0
                spacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: root.dr.columns || ["Track name", "Artist", "Error"]
                    delegate: Controls.Label {
                        required property string modelData
                        required property int index
                        Layout.fillWidth: index === 0
                        Layout.preferredWidth: index === 0 ? -1 : Kirigami.Units.gridUnit * 7
                        text: modelData
                        font.weight: Font.DemiBold
                    }
                }
            }
            Repeater {
                model: root.failed
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    hoverEnabled: false
                    down: false
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Label { Layout.fillWidth: true; text: modelData.title || ""; elide: Text.ElideRight }
                        Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 7; text: modelData.artist || ""; elide: Text.ElideRight; color: Kirigami.Theme.disabledTextColor }
                        Controls.Label {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 7
                            text: modelData.status || modelData.reason || "Unknown error"
                            color: Kirigami.Theme.negativeTextColor
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
