import QtQuick
import Loom
import qs.DCommon.Common

// Loom ARC's Download on an album's or playlist's header: starts it, shows how far it is, and takes a finished one off again.
LoomIconButton {
    id: root
    property string type
    property string itemId
    property bool downloadable: false
    readonly property var row: Roon.arcMode && itemId !== "" ? ArcApi.downloadOf(type, itemId) : null
    readonly property string status: row ? row.status || "" : ""
    readonly property bool working: status === "inProgress"
    readonly property int percent: Math.round((row && row.progress || 0) * 100)
    visible: Roon.arcMode && (downloadable || row !== null)
    iconName: working ? "" : status === "" ? "download" : status === "completed" ? "download_done" : status === "failed" ? "error" : "hourglass_top"
    variant: status === "completed" ? "filled" : "tonal"
    tooltipText: status === "" ? "Download" : status === "completed" ? "Remove from downloads" : status === "failed" ? "Download failed, try again"
           : (working ? "Downloading, " + percent + " %" : "Waiting to download") + ". Click to cancel"
    onClicked: {
        if (status === "" || status === "failed")
            ArcApi.download(type, itemId);
        else
            ArcApi.removeDownload(type, itemId);
    }
    LineText { visible: root.working; anchors.centerIn: parent; text: root.percent + "%"; font.pixelSize: Style.fontSizeSmall - 1; font.weight: Style.fontWeightMedium; color: Style.onSecondaryContainer }
}
