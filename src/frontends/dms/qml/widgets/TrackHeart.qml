import QtQuick
import qs.DCommon.Common
import Loom

// The playing track's heart, Roon's cycle: favorite, banned, none (bans where the library supports them).
LoomIconButton {
    id: root
    readonly property var info: Roon.nowPlayingInfo
    // The queue's row for it, when the page has one: it knows a ban first.
    property var row: null
    readonly property bool fav: !!info.favorite
    readonly property bool banned: !!info.banned || (!!row && !!row.banned)
    property color restColor: Style.onSurfaceVariant
    function toggle() {
        if (banned) Roon.itemAction("track", info.oid, "unban");
        else if (fav) Roon.itemAction("track", info.oid, "ban");
        else Roon.trackAction(info.oid, "favorite");
    }
    visible: !!info.oid
    iconName: banned ? "heart_broken" : "favorite"
    iconFilled: fav || banned
    iconColor: banned ? Style.error : fav ? Style.primary : restColor
    tooltipText: banned ? "Banned" : fav ? "Favorite" : "Not a favorite"
    onClicked: toggle()
}
