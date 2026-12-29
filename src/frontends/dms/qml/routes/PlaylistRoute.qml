import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

PlaylistPage {
    onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint)
    onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
}
