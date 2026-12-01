import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's folder picker, browsing the Core's own filesystem (the folder has to exist where the
// Core runs): the drive (and "Add network share"), the folder path, up, the folders inside,
// "New folder" and Select. Roon.storageBrowse is { drive, drives [{oid, title, subtitle, type,
// error, root, default}] } or { drive, entry, parent, path, isRoot, entries [{oid, name, path,
// restricted, readOnly}] }; it re-emits on every call, so nothing here reacts to the signal itself.
// Select -> chosen(entryOid, path).
Kirigami.Dialog {
    id: root
    readonly property var br: Roon.storageBrowse || ({})
    readonly property var drives: br.drives || []
    readonly property var entries: br.entries || []
    readonly property string shownPath: br.path || ""
    signal chosen(string entry, string path)
    signal addShareRequested

    title: "Choose music storage folder"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Select"
            icon.name: "dialog-ok"
            enabled: !!root.br.entry && !!root.br.path
            onTriggered: { root.chosen(String(root.br.entry), root.shownPath); root.close(); }
        }
    ]
    onAboutToShow: Roon.muse("storageDrives")

    function openEntry(entry) { Roon.muse("storageEntries", { drive: root.br.drive, entry: entry }); }
    function pickDrive(i) {
        const d = root.drives[i];
        if (d) Roon.muse("storageEntries", { drive: d.oid, entry: d.root });
    }

    ColumnLayout {
        spacing: 0

        // drive
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.ComboBox {
                id: driveBox
                Layout.fillWidth: true
                model: root.drives
                textRole: "title"
                displayText: currentIndex >= 0 && root.drives[currentIndex] ? (root.drives[currentIndex].title.trim() || "/") : "Drive"
                currentIndex: Math.max(0, root.drives.findIndex(d => d.oid === root.br.drive))
                onActivated: i => root.pickDrive(i)
            }
            Controls.Button {
                text: "Add network share"
                icon.name: "network-server"
                display: root.width > Kirigami.Units.gridUnit * 30 ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                onClicked: root.addShareRequested()
            }
            Controls.ToolButton {
                visible: driveBox.currentIndex >= 0 && !!root.drives[driveBox.currentIndex] && root.drives[driveBox.currentIndex].type === 1
                icon.name: "edit-delete"
                text: "Remove network share"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                onClicked: removeShare.open()
            }
        }
        // path, up, new folder
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.ToolButton {
                icon.name: "go-up"
                text: "Up"
                display: Controls.AbstractButton.IconOnly
                enabled: !root.br.isRoot && !!root.br.parent
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                onClicked: root.openEntry(root.br.parent)
            }
            Controls.Label {
                Layout.fillWidth: true
                text: root.shownPath || "…"
                elide: Text.ElideMiddle
                font.weight: Font.DemiBold
            }
            Controls.ToolButton {
                icon.name: "folder-new"
                text: "New folder"
                display: Controls.AbstractButton.TextBesideIcon
                enabled: !!root.br.entry
                onClicked: { newFolderField.text = ""; newFolder.open(); }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 16
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.entries
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                text: modelData.name
                icon.name: modelData.restricted ? "folder-locked" : "folder"
                enabled: !modelData.restricted
                onClicked: root.openEntry(modelData.oid)
            }
            Controls.Label {
                anchors.centerIn: parent
                visible: list.count === 0
                text: root.br.entry ? "Empty folder" : "Error loading folder"
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }

    Kirigami.Dialog {
        id: newFolder
        title: "New folder"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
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
            Controls.TextField { id: newFolderField; Layout.fillWidth: true }
        }
    }
    Kirigami.PromptDialog {
        id: removeShare
        title: "Remove drive?"
        subtitle: "Are you sure you want to remove this account information?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: removeShare.close() },
            Kirigami.Action {
                text: "Remove"
                icon.name: "edit-delete"
                onTriggered: { Roon.muse("storageRemoveShare", { drive: root.br.drive }); removeShare.close(); Roon.muse("storageDrives"); }
            }
        ]
    }
}
