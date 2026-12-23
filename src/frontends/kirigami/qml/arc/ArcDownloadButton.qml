import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Loom ARC's Download on an album's or playlist's header: starts it, shows how far it is, and takes a finished one off again.
Controls.ToolButton {
    id: root
    property string type
    property string itemId
    property bool downloadable: false
    readonly property var row: Roon.arcMode && itemId !== "" ? ArcApi.downloadOf(type, itemId) : null
    readonly property string status: row ? row.status || "" : ""
    readonly property bool working: status === "inProgress"
    visible: Roon.arcMode && (downloadable || row !== null)
    icon.name: working ? "" : status === "" ? "folder-download" : status === "completed" ? "folder-downloads-symbolic" : status === "failed" ? "data-error" : "chronometer"
    text: status === "" ? "Download" : status === "completed" ? "Remove from downloads" : status === "failed" ? "Download failed, try again"
        : (working ? "Downloading, " + Math.round((row.progress || 0) * 100) + " %" : "Waiting to download") + ". Click to cancel"
    display: Controls.AbstractButton.IconOnly
    checkable: false
    highlighted: status === "completed"
    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
    Controls.ToolTip.text: text
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    onClicked: {
        if (status === "" || status === "failed")
            ArcApi.download(type, itemId);
        else
            ArcApi.removeDownload(type, itemId);
    }
    Loader {
        anchors.centerIn: parent
        active: root.working && root.visible
        sourceComponent: Controls.Label {
            text: Math.round((root.row && root.row.progress || 0) * 100) + "%"
            font: Ui.smallFont
        }
    }
}
