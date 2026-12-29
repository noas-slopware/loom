import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

PlaylistsPage {
    onOpenPlaylist: oid => win.openPlaylist(oid)
    onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
    onNewPlaylist: playlistActions.get().newPlaylist()
    onNewSmartPlaylist: playlistActions.get().newSmartPlaylist()
    onNewFolder: parentId => playlistActions.get().newFolder(parentId)
    onRenameFolder: (fid, name) => playlistActions.get().renameFolder(fid, name)
}
