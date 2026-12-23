import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's folder chooser (`dialog_filebrowser`), browsing the Core's own filesystem (the folder has to exist where the
// Core runs). The title comes from the caller ("Choose music storage folder", "Choose folder that contains your
// backup", "Choose folder to backup to"). Left: the drives (local ones, network shares with a remove button) and "Add
// network share"; on a phone the drives are a drop-down on top. Right: "Selected folder" with its path as a breadcrumb
// (a click on the drive root or the parent goes there), "Folder listing" with refresh and folder up, the folders with
// "Empty folder" / "Error loading folder", "New folder". Footer: "Select this folder" ("Select" on a phone), "Cancel".
// Roon.storageBrowse is { drive, drives [{oid, title, subtitle, type, error, root, default}] } or { drive, entry,
// parent, path, isRoot, entries [{oid, name, path, restricted, readOnly}] }; it re-emits on every call.
// Select -> chosen(entryOid, path, driveType).
SheetDialog {
    id: root
    readonly property var br: Roon.storageBrowse || ({})
    readonly property var drives: br.drives || []
    readonly property var entries: br.entries || []
    // Roon lists the folders first, then the files with their sizes (storageBrowse.files, sizeText as format_file_size).
    readonly property var listing: entries.map(e => Object.assign({ isDirectory: true }, e)).concat((br.files || []).map(e => Object.assign({}, e, { isDirectory: false })))
    readonly property string shownPath: br.path || ""
    readonly property var currentDrive: drives.find(d => d.oid === br.drive) || null
    // True from a click on a folder until loomd answers.
    property bool loading: false
    // The backup choosers list the Core's Dropbox too, as in Roon; the music folder chooser doesn't.
    property bool dropbox: false
    signal chosen(string entry, string path, int driveType)
    // Kept for callers that open the share dialog themselves; the picker opens its own as well.
    signal addShareRequested

    title: "Choose music storage folder"
    preferredWidth: Kirigami.Units.gridUnit * 38
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.sheet ? "Select" : "Select this folder"
            icon.name: "dialog-ok"
            enabled: !!root.br.entry && !!root.br.path
            onTriggered: {
                root.chosen(String(root.br.entry), root.shownPath, root.currentDrive ? Number(root.currentDrive.type) : 0);
                root.close();
            }
        }
    ]
    onAboutToShow: { loading = true; Roon.muse("storageDrives", { dropbox: root.dropbox }); }
    Connections { target: Roon; function onStorageBrowseChanged() { root.loading = false; } }

    function openEntry(entry) { loading = true; Roon.muse("storageEntries", { drive: root.br.drive, entry: entry }); }
    // Roon's breadcrumb: a click on an ancestor goes up that many folders (storageEntries {up: n}, Drive.CdUp).
    function goUp(levels) { loading = true; Roon.muse("storageEntries", { drive: root.br.drive, entry: root.br.entry, up: levels }); }
    function pickDrive(i) {
        const d = root.drives[i];
        if (d) { loading = true; Roon.muse("storageEntries", { drive: d.oid, entry: d.root }); }
    }
    function refresh() { if (root.br.entry) openEntry(root.br.entry); }
    function driveName(d) { return d ? (String(d.title).trim() || "/") : "Drive"; }
    function addShare() { root.addShareRequested(); share.open(); }
    // The path as breadcrumb parts: every ancestor is clickable (`up` = how many folders to go up).
    readonly property var crumbs: {
        const p = root.shownPath;
        if (p === "")
            return [];
        const parts = p.split("/").filter(x => x !== "");
        const out = [{ text: "/", up: parts.length }];
        for (let i = 0; i < parts.length; ++i)
            out.push({ text: parts[i], up: parts.length - 1 - i });
        return out;
    }

    // One drive of the list.
    component DriveRow: Controls.ItemDelegate {
        id: dr
        required property var modelData
        required property int index
        width: ListView.view ? ListView.view.width : implicitWidth
        highlighted: modelData.oid === root.br.drive
        text: root.driveName(modelData)
        icon.name: modelData.type === 1 ? "folder-network" : "drive-harddisk-symbolic"
        onClicked: root.pickDrive(dr.index)
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon { source: dr.icon.name; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Layout.preferredWidth }
            Controls.Label { Layout.fillWidth: true; text: dr.text; elide: Text.ElideMiddle }
            Controls.ToolButton {
                visible: dr.modelData.type === 1
                icon.name: "window-close"
                display: Controls.AbstractButton.IconOnly
                text: "Remove network share"
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                onClicked: { removeShare.drive = dr.modelData; removeShare.open(); }
            }
        }
    }

    GridLayout {
        columns: root.sheet ? 1 : 3
        columnSpacing: 0
        rowSpacing: 0

        // drives
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: root.sheet ? -1 : Kirigami.Units.gridUnit * 12
            Layout.fillWidth: root.sheet
            spacing: 0
            // phone: a drop-down
            RowLayout {
                visible: root.sheet
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                Controls.ComboBox {
                    Layout.fillWidth: true
                    model: root.drives
                    textRole: "title"
                    displayText: root.driveName(root.currentDrive)
                    currentIndex: Math.max(0, root.drives.findIndex(d => d.oid === root.br.drive))
                    onActivated: i => root.pickDrive(i)
                }
                Controls.ToolButton {
                    visible: !!root.currentDrive && root.currentDrive.type === 1
                    icon.name: "window-close"
                    display: Controls.AbstractButton.IconOnly
                    text: "Remove network share"
                    onClicked: { removeShare.drive = root.currentDrive; removeShare.open(); }
                }
            }
            ListView {
                visible: !root.sheet
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 14
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.drives
                delegate: DriveRow {}
            }
            Controls.Button {
                Layout.margins: Kirigami.Units.largeSpacing
                Layout.fillWidth: true
                text: "Add network share"
                icon.name: "network-server"
                onClicked: root.addShare()
            }
        }

        Kirigami.Separator { visible: !root.sheet; Layout.fillHeight: true }

        // the selected folder and its listing
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Controls.Label {
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: Kirigami.Units.largeSpacing
                text: "Selected folder"
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                spacing: 0
                Repeater {
                    model: root.crumbs
                    delegate: RowLayout {
                        required property var modelData
                        required property int index
                        spacing: 0
                        Controls.Label { visible: index > 1; text: "›"; color: Kirigami.Theme.disabledTextColor }
                        Controls.ToolButton {
                            text: modelData.text
                            flat: true
                            enabled: modelData.up > 0 && !!root.br.entry
                            font.weight: index === root.crumbs.length - 1 ? Font.DemiBold : Font.Normal
                            onClicked: root.goUp(modelData.up)
                        }
                    }
                }
                Controls.Label { visible: root.crumbs.length === 0; text: "…"; leftPadding: Kirigami.Units.largeSpacing }
            }
            // storageBrowse.restricted: Roon's warning for a folder it advises against.
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                visible: !!root.br.restricted
                wrapMode: Text.Wrap
                color: Kirigami.Theme.neutralTextColor
                text: "Using this directory is not recommended in Roon. Using paths in this directory will most likely cause usability and potentially data loss problems now, and in the future."
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { Layout.fillWidth: true; text: "Folder listing"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Controls.ToolButton {
                    icon.name: "view-refresh"
                    display: Controls.AbstractButton.IconOnly
                    text: "Refresh"
                    enabled: !!root.br.entry
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: root.refresh()
                }
                Controls.ToolButton {
                    icon.name: "go-up"
                    display: Controls.AbstractButton.IconOnly
                    text: "Up"
                    enabled: !root.br.isRoot && !!root.br.parent
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: root.openEntry(root.br.parent)
                }
            }
            Kirigami.Separator { Layout.fillWidth: true }
            ListView {
                id: list
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 14
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.listing
                Controls.ScrollBar.vertical: Controls.ScrollBar {}
                delegate: Controls.ItemDelegate {
                    id: fileRow
                    required property var modelData
                    width: ListView.view.width
                    text: modelData.name
                    icon.name: !modelData.isDirectory ? "text-x-generic" : modelData.restricted ? "folder-locked" : "folder"
                    enabled: !modelData.restricted
                    // A file row isn't a folder: tapping it only selects it, as in Roon.
                    onClicked: if (modelData.isDirectory) root.openEntry(modelData.oid)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon { source: fileRow.icon.name; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Layout.preferredWidth; opacity: fileRow.modelData.isDirectory ? 1 : 0.6 }
                        Controls.Label { Layout.fillWidth: true; text: fileRow.text; elide: Text.ElideMiddle; color: fileRow.modelData.isDirectory ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor }
                        Controls.Label { visible: !fileRow.modelData.isDirectory && !!fileRow.modelData.sizeText; text: fileRow.modelData.sizeText || ""; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    }
                }
                Controls.Label {
                    anchors.centerIn: parent
                    visible: list.count === 0 && !root.loading
                    text: root.br.entry ? "Empty folder" : "Error loading folder"
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.BusyIndicator { anchors.centerIn: parent; running: root.loading; visible: running }
            }
            Kirigami.Separator { Layout.fillWidth: true }
            Controls.Button {
                Layout.margins: Kirigami.Units.largeSpacing
                text: "New folder"
                icon.name: "folder-new"
                enabled: !!root.br.entry && !root.loading && !root.br.readOnly
                onClicked: { newFolderField.text = ""; newFolder.open(); }
            }
        }
    }

    StorageShareDialog { id: share }
    SheetDialog {
        id: newFolder
        title: "New folder"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        footerActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: newFolder.close() },
            Kirigami.Action {
                text: "Create"
                icon.name: "folder-new"
                enabled: newFolderField.text.trim() !== ""
                onTriggered: { Roon.muse("storageNewFolder", { drive: root.br.drive, entry: root.br.entry, name: newFolderField.text.trim() }); newFolder.close(); }
            }
        ]
        onOpened: newFolderField.forceActiveFocus()
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Please enter the name of the folder you wish to create"; wrapMode: Text.Wrap; Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 20 }
            Controls.TextField { id: newFolderField; Layout.fillWidth: true; onAccepted: if (text.trim() !== "") { Roon.muse("storageNewFolder", { drive: root.br.drive, entry: root.br.entry, name: text.trim() }); newFolder.close(); } }
        }
    }
    // Roon: "Remove drive?" / "Are you sure you want to remove <drive>?"
    Kirigami.PromptDialog {
        id: removeShare
        property var drive: null
        title: "Remove drive?"
        subtitle: "Are you sure you want to remove " + root.driveName(drive) + "?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: removeShare.close() },
            Kirigami.Action {
                text: "Remove"
                icon.name: "edit-delete"
                onTriggered: { if (removeShare.drive) Roon.muse("storageRemoveShare", { drive: removeShare.drive.oid }); removeShare.close(); }
            }
        ]
    }
}
