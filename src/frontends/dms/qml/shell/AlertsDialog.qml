import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The top bar's warning triangle list (docs: Alerts): background work in progress or finished, and what needs attention
// (warning, error). Roon's own words come in the rows. An action goes to its Settings page (target) or opens its link
// (url); the stale background work notice has Roon's "Remind Me Later".
LoomDialog {
    id: root
    readonly property var a: Roon.alerts || ({})
    readonly property var items: a.items || []
    property var openRow: ({})
    signal openTarget(string target)
    heading: "Alerts"
    dialogWidth: 560
    bodySpacing: 2

    function shotExpand() { root.openRow = { "import": true, "backup-1": true }; }
    function severityIcon(sev, complete) {
        return sev === "error" ? "error" : sev === "warning" ? "warning" : sev === "progress" ? "sync" : complete ? "check_circle" : "info";
    }
    function severityColor(sev) {
        return sev === "error" ? Style.error : sev === "warning" ? Style.tertiary : sev === "progress" ? Style.primary : Style.onSurfaceVariant;
    }
    LineText {
        visible: root.items.length === 0
        width: parent.width
        text: "Nothing needs your attention."
        color: Style.onSurfaceVariant
    }
    // dialog_bgwork's "Next scheduled: Starting at 2 AM (in 5 hours)." (alerts.nextScheduled).
    readonly property var nextSched: a.nextScheduled || null
    LineText {
        visible: !!root.nextSched && !!root.nextSched.text
        width: parent.width
        text: root.nextSched ? (root.nextSched.text || "") : ""
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    Repeater {
        model: root.items
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            readonly property var it: modelData
            readonly property bool open: !!root.openRow[it.id]
            readonly property bool hasMore: !!it.detail
            width: parent.width
            height: content.height + Style.spacingL * 2
            first: index === 0
            last: index === root.items.length - 1
            interactive: hasMore
            onClicked: { const o = Object.assign({}, root.openRow); o[it.id] = !o[it.id]; root.openRow = o; }
            DIcon {
                id: sev
                size: Style.iconSize
                anchors.left: parent.left
                // centred on the title line (it sat at the row's top, 11 px above the title)
                y: content.y + (titleLine.height - height) / 2
                name: root.severityIcon(row.it.severity, row.it.complete)
                color: root.severityColor(row.it.severity)
                filled: row.it.severity === "error" || row.it.severity === "warning"
            }
            Column {
                id: content
                anchors.left: sev.right
                anchors.leftMargin: Style.spacingM
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Style.spacingXS
                Item {
                    id: titleLine
                    width: parent.width
                    height: Math.max(titleText.implicitHeight, row.hasMore ? infoBtn.height : 0)
                    LineText {
                        id: titleText
                        anchors.left: parent.left
                        anchors.right: infoBtn.visible ? infoBtn.left : parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.it.title + (row.it.severity === "progress" ? ":" : "")
                        font.pixelSize: Style.fontSizeLarge
                        font.weight: Style.fontWeightMedium
                    }
                    // Roon's popup_bgwork_info: a black popup with white text explains the row.
                    LoomIconButton {
                        id: infoBtn
                        visible: row.hasMore
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        buttonSize: Style.buttonHeightXS
                        iconName: "info"
                        iconSize: Style.iconSizeMedium
                        tooltipText: "More information"
                        onClicked: infoPopup.shown ? infoPopup.item?.close() : infoPopup.get().open()
                    }
                    Lazy {
                        id: infoPopup
                        LoomPopup {
                            sheet: false
                            parent: infoBtn
                            x: infoBtn.width - width
                            y: infoBtn.height + Style.spacingXS
                            width: Math.min(320, root.width - Style.spacingXL * 2)
                            padding: Style.spacingM
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                            contentItem: LineText {
                                text: row.it.detail || ""
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                                font.pixelSize: Style.fontSizeSmall
                            }
                        }
                    }
                }
                LineText { width: parent.width; text: row.it.text; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant }
                // dialog_background_work_stale: "Next Scheduled: starting at 2 AM (in 5 hours)".
                LineText {
                    visible: row.it.kind === "bgworkStale" && !!root.nextSched && !!root.nextSched.staleText
                    width: parent.width
                    text: root.nextSched ? (root.nextSched.staleText || "") : ""
                    wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant
                }
                Rectangle {
                    visible: !!row.it.progress && row.it.progress.total > 0
                    width: parent.width; height: 6; radius: 3
                    color: Style.secondaryContainer
                    Rectangle {
                        width: parent.width * Math.min(1, ((row.it.progress || {}).done || 0) / Math.max(1, (row.it.progress || {}).total || 1))
                        height: parent.height; radius: 3; color: Style.primary
                    }
                }
                LineText {
                    visible: row.hasMore && row.open
                    width: parent.width
                    text: row.it.detail || ""
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Style.fontSizeSmall
                    color: Style.onSurfaceVariant
                }
                Row {
                    spacing: Style.spacingS
                    topPadding: visible ? Style.spacingXS : 0
                    visible: !!row.it.action || !!row.it.snooze || row.it.kind === "bgworkStale" || row.hasMore
                    LoomButton {
                        visible: !!row.it.action
                        variant: "tonal"
                        buttonHeight: Style.buttonHeightXS
                        text: row.it.action ? row.it.action.label : ""
                        onClicked: {
                            if (row.it.action.url) { Ui.openExternal(row.it.action.url); return; }
                            root.close();
                            root.openTarget(row.it.action.target || "");
                        }
                    }
                    // Storage problems: "Remind me tomorrow", a call loomd names.
                    LoomButton {
                        visible: !!row.it.snooze
                        variant: "text"
                        buttonHeight: Style.buttonHeightXS
                        text: row.it.snooze ? row.it.snooze.label : ""
                        onClicked: Roon.muse(row.it.snooze.call.command, row.it.snooze.call.args)
                    }
                    // Loom's own inline explanation stays next to Roon's info popup.
                    LoomButton {
                        visible: row.hasMore
                        variant: "text"
                        buttonHeight: Style.buttonHeightXS
                        text: row.open ? "Show less" : "Learn more"
                        onClicked: { const o = Object.assign({}, root.openRow); o[row.it.id] = !o[row.it.id]; root.openRow = o; }
                    }
                }
            }
        }
    }
    // Roon's Exports block in the background work dialog: the export running or finished, its counts, and
    // "Clean up" / "Pause all" / "Resume all"; "No current exports." when there is none.
    readonly property var ex: Roon.exportRun || ({})
    readonly property bool hasExport: !!ex.status
    LineText { width: parent.width; topPadding: Style.spacingL; text: "Exports"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
    LineText { visible: !root.hasExport; text: "No current exports."; color: Style.onSurfaceVariant }
    Column {
        visible: root.hasExport
        width: parent.width
        spacing: Style.spacingXS
        LineText { width: parent.width; text: root.ex.title || ""; font.weight: Style.fontWeightMedium }
        LineText { width: parent.width; text: (root.ex.completedTrackCount || 0) + " of " + (root.ex.trackCount || 0) + " tracks"; color: Style.onSurfaceVariant }
        LineText { visible: (root.ex.failedTrackCount || 0) > 0; text: root.ex.failedTrackCount === 1 ? "1 track failed" : root.ex.failedTrackCount + " tracks failed"; color: Style.error }
        LineText { width: parent.width; text: "To get a detailed view of your completed, failed, or in-progress exports, check the exports list."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone; font.pixelSize: Style.fontSizeSmall }
        Row {
            spacing: Style.spacingS
            LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Clean up"; enabled: !!root.ex.dest && !root.ex.running; onClicked: Roon.muse("exportCleanUp") }
            LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Pause all"; enabled: !!root.ex.running; onClicked: Roon.muse("exportPauseAll") }
            LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Resume all"; enabled: !root.ex.running && (root.ex.status === "Paused" || String(root.ex.status).indexOf("Fail") >= 0); onClicked: Roon.muse("exportResumeAll") }
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Done"; onClicked: root.close() } ]
}
