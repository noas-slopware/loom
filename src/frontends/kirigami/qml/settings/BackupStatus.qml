import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Backup status" block (backup_status_immediate / backup_scheduled_row): the progress state while a backup runs
// ("Preparing", "<N>%", "Cancelling", "Unstalling after network issues", "Cleaning up", "Removing old backups", "Stalled due to
// network issues", "Completed", "Installing"), the failure sentence, then the last-run lines ("Last successful backup at ...",
// "Backup canceled at ...", "Backup failed at ... / ..." in the alert colour) and the retention warning. `status` is a backups
// status object {state, percent, lastSuccessMs, lastFailedMs, lastFailedError, retentionStalled}.
ColumnLayout {
    id: root
    property var status: ({})
    readonly property var st: status || ({})
    spacing: 0

    readonly property var errors: ({
        Unauthorized: "Unable to create backup directory",
        MusicPlaying: "Roon cannot start a backup while music is playing",
        AlreadyInProgress: "Another backup has already started",
        NotFound: "Cannot find the backup directory",
        NetworkError: "Unable to connect, please check your internet connection",
        NetworkTimeout: "Unable to connect, please check your internet connection",
        NotAvailable: "Backup directory not available",
        QuotaExceeded: "Selected drive is full",
        UnexpectedError: "Error backing up database"
    })
    function when(ms) { return ms > 0 ? new Date(ms).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""; }
    function progress() {
        const s = st.state || "";
        if (s === "Preparing") return "Preparing";
        if (s === "Copying" || s === "Transferring") return st.percent !== null && st.percent !== undefined ? Math.round(st.percent) + "%" : "Transferring";
        if (s === "Cancelling") return "Cancelling";
        if (s === "Restarting") return "Unstalling after network issues";
        if (s === "Cleaning") return "Cleaning up";
        if (s === "Removing") return "Removing old backups";
        if (s === "NetworkDelayed") return "Stalled due to network issues";
        if (s === "Completed") return "Completed";
        if (s === "Installing") return "Installing";
        return errors[s] || "";
    }
    readonly property bool running: ["Preparing", "Copying", "Transferring", "Cancelling", "Restarting", "Cleaning", "Removing", "NetworkDelayed", "Installing"].indexOf(st.state || "") >= 0
    readonly property bool canceled: st.lastFailedError === "Canceled"
    readonly property real percentValue: st.percent === null || st.percent === undefined ? -1 : st.percent

    RowLayout {
        Layout.fillWidth: true
        visible: root.progress() !== ""
        spacing: Kirigami.Units.smallSpacing
        MeterBar {
            Layout.fillWidth: true
            visible: root.running
            from: 0; to: 100
            indeterminate: root.percentValue < 0
            value: Math.max(0, root.percentValue)
        }
        Controls.Label {
            Layout.fillWidth: !root.running
            text: root.progress()
            font.weight: Font.DemiBold
            color: root.errors[root.st.state] ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            wrapMode: Text.Wrap
        }
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: root.st.lastSuccessMs > 0
        text: "Last successful backup at " + root.when(root.st.lastSuccessMs)
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: root.st.lastFailedMs > 0 && root.canceled
        text: "Backup canceled at " + root.when(root.st.lastFailedMs)
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: root.st.lastFailedMs > 0 && !root.canceled
        text: "Backup failed at " + root.when(root.st.lastFailedMs) + (root.st.lastFailedError ? " / " + (root.errors[root.st.lastFailedError] || root.st.lastFailedError) : "")
        font: Ui.smallFont
        color: Kirigami.Theme.negativeTextColor
        wrapMode: Text.Wrap
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: !!root.st.retentionStalled
        text: "Old backups are no longer being removed from this destination. Check that Roon can read and write every file there."
        font: Ui.smallFont
        color: Kirigami.Theme.negativeTextColor
        wrapMode: Text.Wrap
    }
}
