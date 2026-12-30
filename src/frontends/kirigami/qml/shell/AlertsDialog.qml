import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's background work dialog (dialog_bgwork, topbar.broo:1450-1990): one row per job with its state icon (spinner,
// paused, error, done), the label and the detail line, an info button that explains the row (popup_bgwork_info), then
// the Exports block ("Clean up", "Pause all", "Resume all", "No current exports.", per export "Exporting" / "Paused" /
// "Failed" / "Complete", "N of M tracks", "N tracks failed"). Roon.alerts = { items:[{ id, kind, severity
// info|warning|error|progress, title, text, detail, progress {done,total}, complete, action {label, target | url} }],
// count, total }; Roon.exportRun the export. With only the stale-work alert up it is Roon's
// dialog_background_work_stale instead: "Change Schedule" and "Remind Me Later" (closing it also snoozes).
// Built when first opened (Main's Loader) so the closed window carries none of it.
SheetDialog {
    id: dlg
    readonly property var al: Roon.alerts || ({})
    readonly property var items: al.items || []
    readonly property var ex: Roon.exportRun || ({})
    readonly property bool hasExport: !!ex.status || !!ex.running
    readonly property var stale: items.find(a => a.kind === "bgworkStale") || null
    readonly property bool staleOnly: !!stale && items.filter(a => a.severity === "warning" || a.severity === "error").length === 1
    title: "Background work"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: staleOnly ? [changeAction, remindAction] : [closeAction]
    readonly property Kirigami.Action closeAction: Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: dlg.close() }
    readonly property Kirigami.Action changeAction: Kirigami.Action {
        text: "Change Schedule"
        icon.name: "view-calendar"
        onTriggered: { dlg.close(); root.openSettingsTarget("settings/library"); }
    }
    readonly property Kirigami.Action remindAction: Kirigami.Action {
        text: "Remind Me Later"
        icon.name: "chronometer"
        onTriggered: { Roon.snoozeBackgroundAlert(); dlg.close(); }
    }
    // Clicking away from the stale dialog snoozes too (Roon).
    onRejected: if (staleOnly) Roon.snoozeBackgroundAlert()

    function iconFor(a) {
        if (a.complete) return "dialog-ok";
        return a.severity === "error" ? "dialog-error" : a.severity === "warning" ? "dialog-warning"
             : a.severity === "progress" ? "" : "dialog-information";
    }
    function colorFor(sev) {
        return sev === "error" ? Kirigami.Theme.negativeTextColor : sev === "warning" ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor;
    }
    function act(a) {
        if (!a)
            return;
        dlg.close();
        if (a.url)
            Qt.openUrlExternally(a.url);
        else if (a.target && a.target.indexOf("settings") === 0)
            root.openSettingsTarget(a.target);
    }
    function exportState(e) {
        if (e.running) return e.status === "Paused" ? "Paused" : "Exporting";
        switch (e.status) {
        case "Success": return "Complete";
        case "Paused": return "Paused";
        case "InProgress": return "Exporting";
        case "Queued": return "Queued";
        case "OutOfSpace": return "Failed, out of space";
        case "NotAvailable": return "Failed, destination not available";
        case "NotAuthorized": case "Unauthorized": return "Failed, not authorized";
        default: return "Failed";
        }
    }

    ColumnLayout {
        spacing: 0

        // ---- dialog_background_work_stale
        ColumnLayout {
            visible: dlg.staleOnly
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 3
                wrapMode: Text.Wrap
                text: "Roon hasn't been able to update metadata in over 7 days."
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: !!dlg.stale && !!dlg.stale.detail
                wrapMode: Text.Wrap
                text: dlg.stale ? dlg.stale.detail || "" : ""
            }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "Make sure Roon Server is running, or update your schedule below."
            }
        }

        // ---- dialog_bgwork rows
        Kirigami.PlaceholderMessage {
            visible: !dlg.staleOnly && dlg.items.length === 0 && !dlg.hasExport
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.gridUnit
            text: "No alerts."
            icon.name: "dialog-ok"
        }
        Repeater {
            model: dlg.staleOnly ? [] : dlg.items
            delegate: ColumnLayout {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Separator { Layout.fillWidth: true; visible: row.index > 0 }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.largeSpacing
                    Item {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        Kirigami.Icon {
                            anchors.fill: parent
                            visible: dlg.iconFor(row.modelData) !== ""
                            source: dlg.iconFor(row.modelData)
                            color: dlg.colorFor(row.modelData.severity)
                        }
                        Controls.BusyIndicator {
                            anchors.fill: parent
                            padding: 0
                            visible: dlg.iconFor(row.modelData) === ""
                            running: visible && dlg.opened
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Label {
                            Layout.fillWidth: true
                            text: row.modelData.title || ""
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.text
                            text: row.modelData.text || ""
                            wrapMode: Text.Wrap
                        }
                        MeterBar {
                            Layout.fillWidth: true
                            visible: !!row.modelData.progress && !row.modelData.complete && row.modelData.progress.total > 0
                            from: 0
                            to: row.modelData.progress ? Math.max(1, row.modelData.progress.total) : 1
                            value: row.modelData.progress ? row.modelData.progress.done : 0
                        }
                        RowLayout {
                            visible: !!row.modelData.action || !!row.modelData.snooze || row.modelData.kind === "bgworkStale"
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Button {
                                visible: !!row.modelData.action
                                text: row.modelData.action ? row.modelData.action.label : ""
                                onClicked: dlg.act(row.modelData.action)
                            }
                            // Storage problems: "Remind me tomorrow", a call loomd names.
                            Controls.Button {
                                visible: !!row.modelData.snooze
                                text: row.modelData.snooze ? row.modelData.snooze.label : ""
                                flat: true
                                onClicked: Roon.muse(row.modelData.snooze.call.command, row.modelData.snooze.call.args)
                            }
                            Controls.Button {
                                visible: row.modelData.kind === "bgworkStale"
                                text: "Remind Me Later"
                                flat: true
                                onClicked: Roon.snoozeBackgroundAlert()
                            }
                        }
                    }
                    // popup_bgwork_info: the row's explanation in a small popup.
                    Controls.ToolButton {
                        id: info
                        Layout.alignment: Qt.AlignTop
                        visible: !!row.modelData.detail
                        icon.name: "help-about"
                        text: "More information"
                        display: Controls.AbstractButton.IconOnly
                        checkable: true
                        Controls.ToolTip.visible: ClientOptions.tooltips && (checked || hovered)
                        Controls.ToolTip.text: row.modelData.detail || ""
                        Controls.ToolTip.delay: checked ? 0 : Kirigami.Units.toolTipDelay
                        Controls.ToolTip.timeout: -1
                    }
                }
            }
        }

        // ---- Exports block
        Kirigami.ListSectionHeader {
            visible: !dlg.staleOnly
            Layout.fillWidth: true
            text: "Exports"
        }
        ColumnLayout {
            visible: !dlg.staleOnly
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "To get a detailed view of your completed, failed, or in-progress exports, check the exports list."
                color: Kirigami.Theme.disabledTextColor
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Kirigami.LinkButton { text: "Clean up"; enabled: dlg.hasExport && !dlg.ex.running; onClicked: Roon.muse("exportRunClear") }
                Kirigami.LinkButton { text: "Pause all"; enabled: !!dlg.ex.running && dlg.ex.status !== "Paused"; onClicked: Roon.muse("exportCancel") }
                Kirigami.LinkButton {
                    text: "Resume all"
                    enabled: dlg.ex.status === "Paused" && !!dlg.ex.dest
                    onClicked: Roon.muse("exportRun", { dest: dlg.ex.dest })
                }
            }
            Controls.Label {
                visible: !dlg.hasExport
                text: "No current exports."
                color: Kirigami.Theme.disabledTextColor
            }
            ColumnLayout {
                visible: dlg.hasExport
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { Layout.fillWidth: true; text: dlg.ex.dest || dlg.ex.title || ""; elide: Text.ElideMiddle; font.weight: Font.DemiBold }
                Controls.Label { Layout.fillWidth: true; text: dlg.exportState(dlg.ex) }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: (dlg.ex.trackCount || 0) > 0
                    text: (dlg.ex.completedTrackCount || 0) + " of " + dlg.ex.trackCount + " tracks"
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: (dlg.ex.failedTrackCount || 0) > 0
                    text: dlg.ex.failedTrackCount === 1 ? "1 track failed" : dlg.ex.failedTrackCount + " tracks failed"
                    color: Kirigami.Theme.negativeTextColor
                }
            }
        }
    }
}
