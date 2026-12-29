import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

ArtistPage { entry: win.pageEntry.args.entry || ({}); onOpenArtistAt: (key, e) => win.openArtistAt(key, e); onOpenAlbum: key => win.openAlbum(key); onOpenArtist: key => win.openArtist(key); onOpenWork: key => win.openWork(key); onOpenGenre: name => win.openGenre(name); onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint); onOpenSearch: terms => { win.navigate("search", { terms: terms }); Roon.search(terms); }; onOpenPeople: (title, rows) => win.navigate("viewall", { title: title, rows: rows }) }
