import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The playlist dialogs live in PlaylistEditDialogs (Create/Edit/Move/Folder/Smart Playlist);
// this host keeps their entry points for the window and holds the Genre Editor sheet.
Item {
    id: dialogs

    function openCreatePlaylist() { pl.openCreatePlaylist(); }
    function openCreateSmartPlaylist(appliedCriteria, page) { pl.openCreateSmartPlaylist(appliedCriteria, page); }
    function openCreateFolder(parentId) { pl.openCreateFolder(parentId); }
    function openRenameFolder(folderId, curName) { pl.openRenameFolder(folderId, curName); }
    function openEditPlaylist(oid) { pl.openEditPlaylist(oid); }
    function openMovePlaylist(oid) { pl.openMovePlaylist(oid); }
    function openCopyPlaylist(oid) { pl.openCopyPlaylist(oid); }

    function openGenreEditor(genreName) {
        genreEdSheet.genreName = genreName || "";
        Roon.loadGenreEdit(genreEdSheet.genreName);
        genreEdSheet.open();
    }

    PlaylistEditDialogs { id: pl }

    Kirigami.OverlaySheet {
        id: genreEdSheet
        property string genreName: ""
        readonly property var ed: Roon.genreEdit || ({})
        property bool parentCustom: false
        property string parentOid: ""
        property bool descCustom: false
        property var parentChoices: []
        title: "Edit genre: " + genreName

        onEdChanged: {
            parentCustom = !!ed.parentCustom;
            parentOid = ed.parentOid || "";
            descCustom = !!ed.descriptionCustom;
            genreDescEdit.text = ed.descriptionEdit || ed.descriptionMeta || "";
            const arr = [{ oid: "", name: "No parent" }];
            const src = ed.choices || [];
            for (let i = 0; i < src.length; i++) arr.push(src[i]);
            parentChoices = arr;
        }

        ColumnLayout {
            implicitWidth: Math.min(480, root.width - 48)
            spacing: Kirigami.Units.mediumSpacing
            Controls.CheckBox { text: "Custom parent genre"; checked: genreEdSheet.parentCustom; onToggled: genreEdSheet.parentCustom = checked }
            Controls.ComboBox {
                visible: genreEdSheet.parentCustom
                Layout.fillWidth: true
                model: genreEdSheet.parentChoices
                textRole: "name"
                onActivated: idx => {
                    const item = genreEdSheet.parentChoices[idx];
                    genreEdSheet.parentOid = item ? (item.oid || "") : "";
                }
            }
            Controls.CheckBox { text: "Custom description"; checked: genreEdSheet.descCustom; onToggled: genreEdSheet.descCustom = checked }
            Controls.TextArea { id: genreDescEdit; visible: genreEdSheet.descCustom; Layout.fillWidth: true; Layout.preferredHeight: 140; wrapMode: TextEdit.Wrap }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                PillButton { text: "Cancel"; onClicked: genreEdSheet.close() }
                PillButton {
                    primary: true; text: "Save"
                    onClicked: {
                        Roon.saveGenreEdit({
                            parentCustom: genreEdSheet.parentCustom,
                            parentOid: genreEdSheet.parentOid,
                            descriptionCustom: genreEdSheet.descCustom,
                            description: genreDescEdit.text
                        });
                        genreEdSheet.close();
                    }
                }
            }
        }
    }
}
