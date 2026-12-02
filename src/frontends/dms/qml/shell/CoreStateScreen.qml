import QtQuick
import QtQuick.Controls.Basic
import Loom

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
    color: Theme.surface
    // Roon asks the refused Core for its update state when the window shows (and on "Retry now").
    onMismatchChanged: if (mismatch) Roon.muse("coreVersionCheck", {})
    Component.onCompleted: if (mismatch) Roon.muse("coreVersionCheck", {})

    // Roon's sentence with its help link in it ("... our Help Center ...", "... our community site ...").
    function linked(line, url) {
        if (!url) return line;
        const esc = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;");
        const a = '<a href="' + url + '" style="color:' + Theme.primary + '; text-decoration:none;">';
        for (const w of ["Help Center", "community site", "restore a backup now"]) {
            const i = line.indexOf(w);
            if (i >= 0) return esc(line.substring(0, i)) + (w === "restore a backup now" ? '<a href="loom:backups" style="color:' + Theme.primary + '; text-decoration:none;">' : a) + esc(w) + "</a>" + esc(line.substring(i + w.length));
        }
        return esc(line);
    }
    function follow(link) {
        if (link === "loom:backups") root.openBackups();
        else Ui.openExternal(link);
    }

    Flickable {
        anchors.fill: parent
        contentHeight: Math.max(height, col.height + Ui.spacingXXL * 2)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: col
            width: Math.min(parent.width - Ui.spacingXL * 2, 640)
            x: (parent.width - width) / 2
            y: Math.max(Ui.spacingXXL, (parent.height - height) / 2)
            spacing: Ui.spacingL

            // --- Library loading and database states --------------------------------------------
            BusyIndicator {
                visible: !root.mismatch && root.busy
                running: visible
                anchors.horizontalCenter: parent.horizontalCenter
            }
            Rectangle {
                visible: !root.mismatch && root.failed
                width: 96; height: 96; radius: 48
                anchors.horizontalCenter: parent.horizontalCenter
                color: Theme.errorContainer
                DIcon { anchors.centerIn: parent; name: "sentiment_dissatisfied"; size: 48; color: Theme.onErrorContainer }
            }
            StyledText {
                visible: !root.mismatch && text !== ""
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.ls.title || ""
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.compact ? Ui.fontSizeXXLarge : Ui.fontSizeDisplay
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
                    text: root.linked(modelData, root.ls.helpUrl || "")
                    font.family: Theme.fontFamily
                    font.pixelSize: index === 0 && !root.ls.title ? Ui.fontSizeXLarge : Ui.fontSizeLarge
                    color: index === 0 && !root.ls.title ? Theme.onSurface : Theme.onSurfaceVariant
                    wrapMode: Text.WordWrap
                    onLinkActivated: link => root.follow(link)
                    HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
            }
            DButton {
                visible: !root.mismatch && root.failed && root.ls.state === "corrupt"
                anchors.horizontalCenter: parent.horizontalCenter
                variant: "filled"
                iconName: "settings_backup_restore"
                text: "Backups"
                onClicked: root.openBackups()
            }

            // --- The Core refuses this version -------------------------------------------------
            StyledText {
                visible: root.mismatch
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: ({ softwareUpdateNeeded: "Software update needed", incompatibleVersions: "Incompatible versions",
                         legacy: "One of your devices is running Roon Legacy", upgrade: "Time for an upgrade" })[root.vm.screen] || "Waiting for your Roon Server"
                font.family: Ui.displayFamily(text)
                font.pixelSize: Ui.compact ? Ui.fontSizeXXLarge : Ui.fontSizeDisplay
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            StyledText {
                visible: root.mismatch && text !== ""
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeLarge
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: ({ softwareUpdateNeeded: "Roon is trying to connect, but it looks like one or more devices on your network need a software update.",
                         incompatibleVersions: "Roon is trying to connect but your Roon Server and Roon Remote are running different versions.",
                         upgrade: root.vm.notCompatible ? "This device does not support Roon 2.0" : "Install a new version of Roon to continue." })[root.vm.screen] || ""
            }
            DButton {
                visible: root.mismatch && ["incompatibleVersions", "legacy", "upgrade"].indexOf(root.vm.screen) >= 0
                anchors.horizontalCenter: parent.horizontalCenter
                variant: "text"
                text: "More info"
                onClicked: Ui.openExternal(root.vm.screen === "legacy" ? "https://go.roonlabs.com/Roon/roon2_legacy_versions"
                                         : root.vm.screen === "upgrade" ? "https://go.roonlabs.com/Roon/roon2_incompatible"
                                         : "https://go.roonlabs.com/Roon/incompatible_versions")
            }
            // The two sides, as Roon's device cards: this device (Loom) and the Core.
            Flow {
                visible: root.mismatch
                width: parent.width
                spacing: Ui.spacingM
                Repeater {
                    model: root.mismatch ? [
                        { icon: "dns", name: root.vm.coreName || "Roon Server", version: ((root.vm.serverUpdates || {}).currentVersion || {}).displayValue || "",
                          branch: root.vm.serverBranchLabel || "", status: root.statusText(root.vm.serverUpdates || {}), server: true },
                        { icon: "computer", name: "This PC", version: "", branch: root.vm.localBranchLabel || "", status: "", server: false }
                    ] : []
                    delegate: Rectangle {
                        id: dev
                        required property var modelData
                        width: Ui.compact ? col.width : (col.width - Ui.spacingM) / 2
                        height: devCol.height + Ui.spacingL * 2
                        radius: Theme.radius("l")
                        color: Theme.surfaceContainerLow
                        Column {
                            id: devCol
                            x: Ui.spacingL; y: Ui.spacingL
                            width: parent.width - Ui.spacingL * 2
                            spacing: Ui.spacingXS
                            DIcon { name: dev.modelData.icon; color: Theme.primary }
                            StyledText { width: parent.width; text: dev.modelData.name; font.weight: Ui.fontWeightMedium }
                            StyledText { width: parent.width; visible: text !== ""; text: dev.modelData.version; color: Theme.onSurfaceVariant }
                            StyledText { width: parent.width; visible: text !== ""; text: dev.modelData.branch; color: Theme.onSurfaceVariant }
                            StyledText { width: parent.width; visible: text !== ""; text: dev.modelData.status; color: Theme.primary; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                            Row {
                                visible: dev.modelData.server
                                spacing: Ui.spacingS
                                topPadding: Ui.spacingS
                                DButton {
                                    visible: !!root.vm.updateNowVisible
                                    variant: "filled"; buttonHeight: Ui.buttonHeightXS
                                    text: ((root.vm.serverUpdates || {}).status === "pending") ? "Relaunch" : "Update now"
                                    enabled: !(root.vm.serverUpdates || {}).updateWorking
                                    onClicked: Roon.muse("coreVersionUpdate", {})
                                }
                                DButton {
                                    visible: !!root.vm.retryNowVisible
                                    variant: "tonal"; buttonHeight: Ui.buttonHeightXS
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
                font.family: Theme.fontFamily
                font.pixelSize: Ui.fontSizeMedium
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                text: "In order to connect, first click \"Update now\" above. For more information about resolving mismatched versions visit our "
                      + '<a href="https://go.roonlabs.com/Roon/incompatible_versions" style="color:' + Theme.primary + '; text-decoration:none;">Help Center</a>.'
                onLinkActivated: link => Ui.openExternal(link)
            }

            DButton {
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
