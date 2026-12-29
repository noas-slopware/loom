import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

AlbumPage { highlight: win.pageEntry.args.highlight || []; onOpenPlaylist: oid => win.openPlaylist(oid); onOpenTag: id => win.openTag(id); onOpenAlbum: key => win.openAlbum(key); onOpenWork: key => win.openWork(key); onOpenGenre: name => win.navigate("genre", { name: name }); onOpenArtist: key => win.openArtist(key); onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint); onShowImages: { if (Roon.album.oid) albumImagesDlg.openFor(String(Roon.album.oid), Roon.album.title); } onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint) }
