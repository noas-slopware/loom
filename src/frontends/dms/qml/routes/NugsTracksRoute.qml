import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

NugsTracksPage { tracks: win.pageEntry.args.tracks || []; onTrackMenu: (oid, item) => win.openTrackMenu(oid, item, { context: "search" }) }
