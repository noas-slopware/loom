import QtQuick
import QtQuick.Controls.Basic
import Loom

// The top bar's warning triangle list (docs: Alerts): background work in progress or finished, and what needs attention
// (warning, error). Roon's own words come in the rows. An action goes to its Settings page (target) or opens its link
// (url); the stale background work notice has Roon's "Remind Me Later".
DDialog {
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
        return sev === "error" ? Theme.error : sev === "warning" ? Theme.tertiary : sev === "progress" ? Theme.primary : Theme.onSurfaceVariant;
    }
    StyledText {
        visible: root.items.length === 0
        width: parent.width
        text: "Nothing needs your attention."
        color: Theme.onSurfaceVariant
    }
    // dialog_bgwork's "Next scheduled: Starting at 2 AM (in 5 hours)." (alerts.nextScheduled).
    readonly property var nextSched: a.nextScheduled || null
    StyledText {
        visible: !!root.nextSched && !!root.nextSched.text
        width: parent.width
        text: root.nextSched ? (root.nextSched.text || "") : ""
        color: Theme.onSurfaceVariant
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
            height: content.height + Ui.spacingL * 2
            first: index === 0
            last: index === root.items.length - 1
            restColor: Theme.surfaceContainerLow
            interactive: hasMore
            onClicked: { const o = Object.assign({}, root.openRow); o[it.id] = !o[it.id]; root.openRow = o; }
            DIcon {
                id: sev
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.topMargin: 2
                name: root.severityIcon(row.it.severity, row.it.complete)
                color: root.severityColor(row.it.severity)
                filled: row.it.severity === "error" || row.it.severity === "warning"
            }
            Column {
                id: content
                anchors.left: sev.right
                anchors.leftMargin: Ui.spacingM
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingXS
                Item {
                    width: parent.width
                    height: Math.max(titleText.implicitHeight, row.hasMore ? infoBtn.height : 0)
                    StyledText {
                        id: titleText
                        anchors.left: parent.left
                        anchors.right: infoBtn.visible ? infoBtn.left : parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.it.title + (row.it.severity === "progress" ? ":" : "")
                        font.pixelSize: Ui.fontSizeLarge
                        font.weight: Ui.fontWeightMedium
                    }
                    // Roon's popup_bgwork_info: a black popup with white text explains the row.
                    DIconButton {
                        id: infoBtn
                        visible: row.hasMore
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        buttonSize: Ui.buttonHeightXS
                        icon: "info"
                        iconSize: Ui.iconSizeMedium
                        tooltip: "More information"
                        onClicked: infoPopup.opened ? infoPopup.close() : infoPopup.open()
                    }
                    Popup {
                        id: infoPopup
                        parent: infoBtn
                        x: infoBtn.width - width
                        y: infoBtn.height + Ui.spacingXS
                        width: Math.min(320, root.width - Ui.spacingXL * 2)
                        padding: Ui.spacingM
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                        background: Rectangle { color: Theme.inverseSurface; radius: Theme.radius("s") }
                        contentItem: StyledText {
                            text: row.it.detail || ""
                            color: Theme.inverseOnSurface
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            font.pixelSize: Ui.fontSizeSmall
                        }
                    }
                }
                StyledText { width: parent.width; text: row.it.text; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant }
                // dialog_background_work_stale: "Next Scheduled: starting at 2 AM (in 5 hours)".
                StyledText {
                    visible: row.it.kind === "bgworkStale" && !!root.nextSched && !!root.nextSched.staleText
                    width: parent.width
                    text: root.nextSched ? (root.nextSched.staleText || "") : ""
                    wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant
                }
                Rectangle {
                    visible: !!row.it.progress && row.it.progress.total > 0
                    width: parent.width; height: 6; radius: 3
                    color: Theme.secondaryContainer
                    Rectangle {
                        width: parent.width * Math.min(1, ((row.it.progress || {}).done || 0) / Math.max(1, (row.it.progress || {}).total || 1))
                        height: parent.height; radius: 3; color: Theme.primary
                    }
                }
                StyledText {
                    visible: row.hasMore && row.open
                    width: parent.width
                    text: row.it.detail || ""
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Ui.fontSizeSmall
                    color: Theme.onSurfaceVariant
                }
                Row {
                    spacing: Ui.spacingS
                    topPadding: visible ? Ui.spacingXS : 0
                    visible: !!row.it.action || row.it.kind === "bgworkStale" || row.hasMore
                    DButton {
                        visible: !!row.it.action
                        variant: "tonal"
                        buttonHeight: Ui.buttonHeightXS
                        text: row.it.action ? row.it.action.label : ""
                        onClicked: {
                            if (row.it.action.url) { Ui.openExternal(row.it.action.url); return; }
                            root.close();
                            root.openTarget(row.it.action.target || "");
                        }
                    }
                    DButton {
                        visible: row.it.kind === "bgworkStale"
                        variant: "text"
                        buttonHeight: Ui.buttonHeightXS
                        text: "Remind Me Later"
                        onClicked: Roon.snoozeBackgroundAlert()
                    }
                    // dialog_background_work_stale: "Change Schedule" (Settings > Library) and the help link.
                    DButton {
                        visible: row.it.kind === "bgworkStale"
                        variant: "text"
                        buttonHeight: Ui.buttonHeightXS
                        text: "Change Schedule"
                        onClicked: { root.close(); root.openTarget("settings/library"); }
                    }
                    DButton {
                        visible: row.it.kind === "bgworkStale"
                        variant: "text"
                        buttonHeight: Ui.buttonHeightXS
                        text: "Learn more"
                        onClicked: Ui.openExternal("https://go.roonlabs.com/Roon/Help_BackgroundWork")
                    }
                    // Loom's own inline explanation stays next to Roon's info popup.
                    DButton {
                        visible: row.hasMore
                        variant: "text"
                        buttonHeight: Ui.buttonHeightXS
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
    StyledText { width: parent.width; topPadding: Ui.spacingL; text: "Exports"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
    StyledText { visible: !root.hasExport; text: "No current exports."; color: Theme.onSurfaceVariant }
    Column {
        visible: root.hasExport
        width: parent.width
        spacing: Ui.spacingXS
        StyledText { width: parent.width; text: root.ex.title || ""; font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; text: (root.ex.completedTrackCount || 0) + " of " + (root.ex.trackCount || 0) + " tracks"; color: Theme.onSurfaceVariant }
        StyledText { visible: (root.ex.failedTrackCount || 0) > 0; text: root.ex.failedTrackCount === 1 ? "1 track failed" : root.ex.failedTrackCount + " tracks failed"; color: Theme.error }
        StyledText { width: parent.width; text: "To get a detailed view of your completed, failed, or in-progress exports, check the exports list."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone; font.pixelSize: Ui.fontSizeSmall }
        Row {
            spacing: Ui.spacingS
            DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Clean up"; enabled: !!root.ex.dest && !root.ex.running; onClicked: Roon.muse("exportCleanUp") }
            DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Pause all"; enabled: !!root.ex.running; onClicked: Roon.muse("exportPauseAll") }
            DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Resume all"; enabled: !root.ex.running && (root.ex.status === "Paused" || String(root.ex.status).indexOf("Fail") >= 0); onClicked: Roon.muse("exportResumeAll") }
        }
    }
    buttons: [ DButton { variant: "text"; text: "Done"; onClicked: root.close() } ]
}
