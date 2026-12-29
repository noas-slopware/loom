import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Row browsers. Tracks and history rows: click plays the track, ⋯ is the track menu.
TracksPage { onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint) }
