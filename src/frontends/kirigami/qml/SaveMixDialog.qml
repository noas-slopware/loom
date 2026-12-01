import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// popup_save_mix (DT-127): "Rename playlist" over a "Name" input (default "Daily Mix: <subject>"), the folder row
// with "Select Folder" ("All playlists" for the root), "Save" and "Cancel". Errors "Enter a valid name" and
// "There was an Unexpected error: <status>" come from loomd (mix.saveError) in a banner that closes.
SheetDialog {
    id: root
    property string mixOid: ""
    property string defaultName: ""
    property string folderId: ""
    property string folderName: "All playlists"
    property bool dismissed: false
    readonly property string error: (Roon.mix && Roon.mix.oid === mixOid && Roon.mix.saveError) ? Roon.mix.saveError : ""
    readonly property string savedName: (Roon.mix && Roon.mix.oid === mixOid && Roon.mix.saved) ? Roon.mix.saved : ""

    function openFor(oid, name) {
        mixOid = oid;
        defaultName = name;
        nameField.text = name;
        folderId = "";
        folderName = "All playlists";
        dismissed = false;
        open();
    }
    function save() {
        dismissed = false;
        const args = { oid: mixOid, name: nameField.text.trim() };
        if (folderId !== "")
            args.folder = folderId;
        Roon.muse("saveMix", args);
    }
    // A save that went through closes the popup (the Core answers with mix.saved).
    onSavedNameChanged: if (opened && savedName !== "") close()

    title: "Rename playlist"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    onOpened: { nameField.forceActiveFocus(); nameField.selectAll(); }
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; onTriggered: root.save() }
    ]
    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: root.error !== "" && !root.dismissed
            type: Kirigami.MessageType.Error
            text: root.error
            showCloseButton: true
            onVisibleChanged: if (!visible) root.dismissed = true
        }
        Controls.Label { text: "Name"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.TextField {
            id: nameField
            Layout.fillWidth: true
            placeholderText: "Name"
            selectByMouse: true
            onAccepted: root.save()
        }
        RowLayout {
            Layout.fillWidth: true
            Kirigami.Icon {
                source: "folder"
                isMask: true
                color: Kirigami.Theme.disabledTextColor
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Layout.preferredWidth
            }
            Controls.Label { Layout.fillWidth: true; text: root.folderName; elide: Text.ElideRight }
            Controls.Button {
                id: folderButton
                text: "Select Folder"
                icon.name: "folder-open"
                Accessible.role: Accessible.ButtonMenu
                onClicked: folderMenu.popup(folderButton, 0, folderButton.height)
                SheetMenu {
                    id: folderMenu
                    Controls.MenuItem { text: "All playlists"; onTriggered: { root.folderId = ""; root.folderName = "All playlists"; } }
                    Repeater {
                        model: (Roon.playlistFolders || []).filter(f => !!f.custom)
                        delegate: Controls.MenuItem {
                            required property var modelData
                            text: modelData.name || ""
                            icon.name: "folder"
                            onTriggered: { root.folderId = modelData.id; root.folderName = modelData.name || ""; }
                        }
                    }
                }
            }
        }
    }
}
