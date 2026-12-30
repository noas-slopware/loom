import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Storage: the "Folders" list (Roon's `settings_storage`), the legacy iTunes libraries, "Add folder" and the
// dialogs behind them. The Folders dialog Roon opens from the importer (SettingsFoldersDialog) shows this same list.
ColumnLayout {
    id: root
    spacing: 0
    readonly property var info: Roon.storage || ({})
    readonly property var itunes: info.itunes || ({})
    readonly property var issues: Ui.listOf(info.issues)
    property var legacyLocation: null

    // Screenshot / deep-link hook: open one of this section's dialogs by name.
    function openDialog(which) {
        if (which === "storage") storageDialog.openAdd();
        else if (which === "storageedit") { const l = (Roon.storage.locations || []).find(x => x.canEditOptions && x.type === "CIFSShare") || (Roon.storage.locations || []).find(x => x.canEditOptions); if (l) storageDialog.openEdit(l); }
        else if (which === "storagepicker") { storageDialog.openAdd(); storageDialog.openPicker(); }
        else if (which === "storageshare") storageShare.open();
        else if (which === "storageremove") { const l = (Roon.storage.locations || []).find(x => x.canRemove); if (l) Roon.muse("storageRemove", { oid: l.oid }); }
        else if (which === "itunesremove") { const l = (root.itunes.locations || [])[0]; if (l) { root.legacyLocation = l; legacyDialog.open(); } }
    }
    function addFolder() { storageDialog.openAdd(); }
    function editFolder(loc) { storageDialog.openEdit(loc); }

    // Roon's row status: one line, then the counts; an offline reason is an alert line with "edit this folder".
    function statusLine(l) {
        if (l.offlineReason === "Removing")
            return "Removing folder...";
        if (!l.isEnabled || !l.isOnline)
            return "";
        const p = [];
        if (l.isScanning) p.push("Scanning now...");
        else if (l.type === "CIFSShare") p.push("Connected");
        else if (l.realTime) p.push("Watching for new files in real time");
        else p.push(l.lastScanMs > 0 ? "Last scanned: " + new Date(l.lastScanMs).toLocaleString(Qt.locale(), Locale.ShortFormat) : "Never scanned");
        return p.join(" · ");
    }
    function countsLine(l) {
        if (l.offlineReason === "Removing" || !l.isEnabled)
            return "";
        const t = Number(l.musicFileCount) || 0, f = Number(l.scannedFileCount) || 0;
        const out = [];
        out.push(t === 1 ? "1 track imported" : t.toLocaleString(Qt.locale(), "f", 0) + " tracks imported");
        out.push(f === 1 ? "1 file scanned" : f.toLocaleString(Qt.locale(), "f", 0) + " files scanned");
        return out.join(" · ");
    }
    // The alert text for a location that is not usable; the words "edit this folder" are the link.
    function alertText(l) {
        if (l.offlineReason === "Removing")
            return "";
        if (!l.isEnabled)
            return "This folder is disabled.";
        if (l.isOnline)
            return "";
        const edit = "<a href=\"edit\">edit this folder</a>";
        if (l.offlineReason === "DirectoryEmpty")
            return "This directory appears to be empty. Add some files or " + edit + " if it's been moved.";
        if (l.offlineReason === "DriveNotReady")
            return "This drive is not available. Check the drive or " + edit + " if it's been moved.";
        return "This directory is not available. Check the directory or " + edit + " if it's been moved.";
    }

    // What Roon OS says about its drives, where there is something.
    FormCard.FormHeader { title: "Storage problems"; visible: root.issues.length > 0 }
    FormCard.FormCard {
        visible: root.issues.length > 0
        Repeater {
            model: root.issues
            delegate: ColumnLayout {
                id: issue
                required property var modelData
                required property int index
                readonly property bool loud: modelData.severity === "error" && !modelData.snoozed
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: issue.index > 0 }
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    hoverEnabled: false
                    background: null
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            Layout.alignment: Qt.AlignTop
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                            source: issue.modelData.severity === "error" ? "dialog-error" : "dialog-warning"
                            opacity: issue.modelData.snoozed ? 0.5 : 1
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: issue.modelData.title || ""; wrapMode: Text.Wrap }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: issue.modelData.drive || ""
                                elide: Text.ElideRight
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: issue.modelData.text || ""
                                wrapMode: Text.Wrap
                                font: Ui.smallFont
                                color: issue.loud ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                            }
                            Controls.Button {
                                Layout.topMargin: Kirigami.Units.smallSpacing
                                icon.name: "chronometer"
                                text: issue.modelData.snoozed ? "Reminder tomorrow" : "Remind me tomorrow"
                                enabled: !issue.modelData.snoozed
                                onClicked: Roon.muse("storageIssueSnooze", { key: issue.modelData.key })
                            }
                        }
                    }
                }
            }
        }
        FormCard.FormDelegateSeparator { visible: !!root.info.issuesUrl }
        FormCard.FormButtonDelegate {
            visible: !!root.info.issuesUrl
            text: "Open Roon OS Storage settings"
            icon.name: "internet-services"
            onClicked: Qt.openUrlExternally(root.info.issuesUrl)
        }
    }

    FormCard.FormHeader { title: "Folders" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: "Roon will monitor folders for new music."
            description: "Your files are left in the folder and won't be copied or modified in any way, unless you explicitly choose to add or delete them from your library."
        }
        Repeater {
            id: locList
            model: root.info.locations || []
            delegate: ColumnLayout {
                id: loc
                required property var modelData
                readonly property bool hasMenu: modelData.offlineReason !== "Removing" && (modelData.canRescan || modelData.canEnableDisable || modelData.canEditLocation || modelData.canEditOptions || modelData.canRemove)
                readonly property string alert: root.alertText(modelData)
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator {}
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    hoverEnabled: false
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                            source: loc.modelData.type === "CIFSShare" ? "folder-network" : "folder"
                            opacity: loc.modelData.isEnabled ? 1 : 0.5
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: loc.modelData.name || "Folder"; elide: Text.ElideRight }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: !!loc.modelData.path
                                text: loc.modelData.path || ""
                                elide: Text.ElideMiddle
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                            RowLayout {
                                spacing: Kirigami.Units.smallSpacing
                                visible: loc.modelData.offlineReason === "Removing"
                                Controls.BusyIndicator { running: parent.visible; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                                Controls.Label { text: "Removing folder..."; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: loc.modelData.offlineReason !== "Removing" && text !== ""
                                text: root.statusLine(loc.modelData)
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: root.countsLine(loc.modelData)
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: loc.alert !== ""
                                text: loc.alert
                                textFormat: Text.StyledText
                                linkColor: loc.modelData.isEnabled ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                                wrapMode: Text.Wrap
                                font: Ui.smallFont
                                color: loc.modelData.isEnabled ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                                onLinkActivated: root.editFolder(loc.modelData)
                            }
                        }
                        Controls.ToolButton {
                            id: locMore
                            visible: loc.hasMenu
                            icon.name: "overflow-menu"
                            text: "More"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: locMenu.popup(locMore, locMore.width - locMenu.width, locMore.height)
                            SheetMenu {
                                id: locMenu
                                Controls.MenuItem {
                                    visible: !!loc.modelData.canRescan
                                    height: visible ? implicitHeight : 0
                                    text: "Force rescan"
                                    icon.name: "view-refresh"
                                    onTriggered: Roon.muse("storageRescan", { oid: loc.modelData.oid })
                                }
                                Controls.MenuItem {
                                    visible: !!loc.modelData.canEnableDisable
                                    height: visible ? implicitHeight : 0
                                    text: loc.modelData.isEnabled ? "Disable" : "Enable"
                                    icon.name: loc.modelData.isEnabled ? "media-playback-pause" : "media-playback-start"
                                    onTriggered: Roon.muse(loc.modelData.isEnabled ? "storageDisable" : "storageEnable", { oid: loc.modelData.oid })
                                }
                                Controls.MenuItem {
                                    visible: !!loc.modelData.canEditLocation || !!loc.modelData.canEditOptions
                                    height: visible ? implicitHeight : 0
                                    text: "Edit"
                                    icon.name: "document-edit"
                                    onTriggered: root.editFolder(loc.modelData)
                                }
                                Controls.MenuItem {
                                    visible: !!loc.modelData.canRemove
                                    height: visible ? implicitHeight : 0
                                    text: "Remove"
                                    icon.name: "edit-delete"
                                    // Roon removes a normal folder at once ("Removing folder..." row state from loomd); only a legacy
                                    // iTunes library asks first (legacyDialog below).
                                    onTriggered: Roon.muse("storageRemove", { oid: loc.modelData.oid })
                                }
                            }
                        }
                    }
                }
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Add folder"
            icon.name: "folder-new"
            onClicked: root.addFolder()
        }
    }

    // Roon's second list, for the old iTunes importer (Roon 1.2 and older).
    FormCard.FormHeader { title: "iTunes Libraries (Roon 1.2 and older)"; visible: !!root.itunes.supported && (root.itunes.locations || []).length > 0 }
    FormCard.FormCard {
        visible: !!root.itunes.supported && (root.itunes.locations || []).length > 0
        Repeater {
            model: root.itunes.locations || []
            delegate: ColumnLayout {
                id: it
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: it.index > 0 }
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    hoverEnabled: false
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon { source: "folder-music"; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Layout.preferredWidth; opacity: it.modelData.isEnabled ? 1 : 0.5 }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: it.modelData.name || "iTunes Library"; elide: Text.ElideRight }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: !it.modelData.isEnabled ? "Disabled" : it.modelData.isOnline ? "Connected" : "This directory is not available."
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }
                        Controls.ToolButton {
                            visible: !!it.modelData.canRemove
                            icon.name: "edit-delete"
                            display: Controls.AbstractButton.IconOnly
                            text: "Remove"
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: { root.legacyLocation = it.modelData; legacyDialog.open(); }
                        }
                    }
                }
            }
        }
    }

    SettingsStorageDialog { id: storageDialog }
    StorageShareDialog { id: storageShare }
    SettingsITunesRemoveDialog {
        id: legacyDialog
        onConfirmed: { if (root.legacyLocation) Roon.muse("storageRemove", { oid: root.legacyLocation.oid }); }
    }
}
