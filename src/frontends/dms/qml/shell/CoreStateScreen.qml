import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Full-pane screens for a Core that can't show its library yet (Roon's login.broo windows):
// - libraryStatus (win_apploading, win_database_is_corrupt, win_database_storage_unavailable): database
//   update / optimising with a spinner, the failure screens with Roon's lines, the help link and
//   "Select a different Roon Server";
// - coreVersionMismatch (win_disconnected_broker): "Software update needed", "Incompatible versions",
//   "One of your devices is running Roon Legacy", "Time for an upgrade", with the Core's card,
//   "Update now" / "Retry now" (coreVersionUpdate / coreVersionCheck).
Rectangle {
    id: root
    signal chooseCore
    signal openBackups
    readonly property var ls: Roon.libraryStatus || ({})
    readonly property var vm: Roon.coreVersionMismatch || ({})
    readonly property bool mismatch: !!vm.active
    readonly property bool busy: ["upgrading", "cleaning"].indexOf(ls.state) >= 0
    readonly property bool failed: ["failed", "incompatible", "cannotOpen", "corrupt", "storageUnavailable"].indexOf(ls.state) >= 0
    readonly property bool shown: mismatch || (Roon.internalLink === "connected" && (busy || failed))
    visible: shown
    color: Style.hostSurface
    // Roon asks the refused Core for its update state when the window shows (and on "Retry now").
    onMismatchChanged: if (mismatch) Roon.muse("coreVersionCheck", {})
    Component.onCompleted: if (mismatch) Roon.muse("coreVersionCheck", {})

    // Roon's sentence with its restore-a-backup action in it ("... restore a backup now ...").
    function linked(line) {
        const esc = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;");
        const w = "restore a backup now";
        const i = line.indexOf(w);
        if (i >= 0) return esc(line.substring(0, i)) + '<a href="loom:backups" style="color:' + Style.primary + '; text-decoration:none;">' + esc(w) + "</a>" + esc(line.substring(i + w.length));
        return esc(line);
    }
    function follow(link) {
        if (link === "loom:backups") root.openBackups();
    }

    DFlickable {
        anchors.fill: parent
        contentHeight: Math.max(height, col.height + (Style.spacingXL + Style.spacingS) * 2)
        clip: true
        Column {
            id: col
            width: Math.min(parent.width - Style.spacingXL * 2, 640)
            x: (parent.width - width) / 2
            y: Math.max((Style.spacingXL + Style.spacingS), (parent.height - height) / 2)
            spacing: Style.spacingL

            // --- Library loading and database states --------------------------------------------
            DLoadingIndicator {
                visible: !root.mismatch && root.busy
                running: visible
                anchors.horizontalCenter: parent.horizontalCenter
            }
            Rectangle {
                visible: !root.mismatch && root.failed
                width: 96; height: 96; radius: 48
                anchors.horizontalCenter: parent.horizontalCenter
                color: Style.errorContainer
                DIcon { anchors.centerIn: parent; name: "sentiment_dissatisfied"; size: 48; color: Style.onErrorContainer }
            }
            LineText {
                visible: !root.mismatch && text !== ""
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.ls.title || ""
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.compact ? Style.fontSizeXXLarge : Style.fontSizeDisplay
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            Repeater {
                model: root.mismatch ? [] : (root.ls.lines || [])
                delegate: Text {
                    required property string modelData
                    required property int index
                    width: col.width
                    horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.RichText
                    text: root.linked(modelData)
                    font.family: Style.fontFamily
                    font.pixelSize: index === 0 && !root.ls.title ? Style.fontSizeXLarge : Style.fontSizeLarge
                    color: index === 0 && !root.ls.title ? Style.onSurface : Style.onSurfaceVariant
                    wrapMode: Text.WordWrap
                    onLinkActivated: link => root.follow(link)
                    HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
            }
            LoomButton {
                visible: !root.mismatch && root.failed && root.ls.state === "corrupt"
                anchors.horizontalCenter: parent.horizontalCenter
                variant: "filled"
                iconName: "settings_backup_restore"
                text: "Backups"
                onClicked: root.openBackups()
            }

            // --- The Core refuses this version -------------------------------------------------
            LineText {
                visible: root.mismatch
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: ({ softwareUpdateNeeded: "Software update needed", incompatibleVersions: "Incompatible versions",
                         legacy: "One of your devices is running Roon Legacy", upgrade: "Time for an upgrade" })[root.vm.screen] || "Waiting for your Roon Server"
                font.family: Ui.displayFamily(text)
                font.pixelSize: Ui.compact ? Style.fontSizeXXLarge : Style.fontSizeDisplay
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            LineText {
                visible: root.mismatch && text !== ""
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeLarge
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: ({ softwareUpdateNeeded: "Loom is trying to connect, but it looks like one or more devices on your network need a software update.",
                         incompatibleVersions: "Loom is trying to connect but your Roon Server and Loom are running different versions.",
                         upgrade: root.vm.notCompatible ? "This device does not support Roon 2.0" : "Install a new version of Loom to continue." })[root.vm.screen] || ""
            }
            // The two sides, as Roon's device cards: this device (Loom) and the Core.
            Flow {
                visible: root.mismatch
                width: parent.width
                spacing: Style.spacingM
                Repeater {
                    model: root.mismatch ? [
                        { icon: "dns", name: root.vm.coreName || "Roon Server", version: ((root.vm.serverUpdates || {}).currentVersion || {}).displayValue || "",
                          branch: root.vm.serverBranchLabel || "", status: root.statusText(root.vm.serverUpdates || {}), server: true },
                        { icon: "computer", name: "This PC", version: "", branch: root.vm.localBranchLabel || "", status: "", server: false }
                    ] : []
                    delegate: Rectangle {
                        id: dev
                        required property var modelData
                        width: Ui.compact ? col.width : (col.width - Style.spacingM) / 2
                        height: devCol.height + Style.spacingL * 2
                        radius: Style.cornerRadiusL
                        color: Style.hostChipSurface
                        Column {
                            id: devCol
                            x: Style.spacingL; y: Style.spacingL
                            width: parent.width - Style.spacingL * 2
                            spacing: Style.spacingXS
                            DIcon { size: Style.iconSize; name: dev.modelData.icon; color: Style.primary }
                            LineText { width: parent.width; text: dev.modelData.name; font.weight: Style.fontWeightMedium }
                            LineText { width: parent.width; visible: text !== ""; text: dev.modelData.version; color: Style.onSurfaceVariant }
                            LineText { width: parent.width; visible: text !== ""; text: dev.modelData.branch; color: Style.onSurfaceVariant }
                            LineText { width: parent.width; visible: text !== ""; text: dev.modelData.status; color: Style.primary; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                            Row {
                                visible: dev.modelData.server
                                spacing: Style.spacingS
                                topPadding: Style.spacingS
                                LoomButton {
                                    visible: !!root.vm.updateNowVisible
                                    variant: "filled"; buttonHeight: Style.buttonHeightXS
                                    text: ((root.vm.serverUpdates || {}).status === "pending") ? "Relaunch" : "Update now"
                                    enabled: !(root.vm.serverUpdates || {}).updateWorking
                                    onClicked: Roon.muse("coreVersionUpdate", {})
                                }
                                LoomButton {
                                    visible: !!root.vm.retryNowVisible
                                    variant: "tonal"; buttonHeight: Style.buttonHeightXS
                                    text: "Retry now"
                                    onClicked: Roon.muse("coreVersionCheck", {})
                                }
                            }
                        }
                    }
                }
            }
            Text {
                visible: root.mismatch && root.vm.screen === "softwareUpdateNeeded"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.RichText
                font.family: Style.fontFamily
                font.pixelSize: Style.fontSizeMedium
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                text: "In order to connect, first click \"Update now\" above."
            }

            LoomButton {
                visible: root.failed || root.mismatch
                anchors.horizontalCenter: parent.horizontalCenter
                variant: "text"
                text: root.ls.switchCoreLabel || "Select a different Roon Server"
                onClicked: root.chooseCore()
            }
        }
    }
    // The Core's update state in Roon's own lines (settings_about.broo); a state Roon has no line for shows nothing.
    function statusText(u) {
        switch (u.status) {
        case "upToDate": return "You have the latest version installed.";
        case "checking": return "Checking for an update";
        case "available": return "An update is ready to be downloaded.";
        case "downloading": return "Downloading";
        case "pending": return "An update is awaiting relaunch.";
        case "error": return "There was an error checking for an update.";
        default: return "";
        }
    }
}
