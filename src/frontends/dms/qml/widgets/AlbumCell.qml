import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// One cover in a browser grid: art, bold title, artist under it (Roon's layout).
Item {
    id: root
    property string imageKey
    property string title
    property string subtitle
    property string detail
    property bool circle: false
    property bool compilation: false   // the album is a compilation; the badge shows per Settings > Show compilation badge
    property string overline           // streaming shelves: the release date above the title
    property bool explicitContent: false
    property bool tidal: false         // TIDAL mark in the badge corner
    property bool inLibrary: false     // streaming album also in the user's library
    // The album row the cell shows: its Customize album display badges (favorite, listen later, banned, Qobuz,
    // KKBOX, nugs, MQA, live, bootleg, version) read from it, each behind its own switch (the album... prefs).
    property var row: null
    readonly property var badgeRow: row || ({})
    readonly property bool plain: !circle
    readonly property bool badgeFavorite: plain && badgeRow.favorite === true && Roon.prefs.albumFavorite !== false
    readonly property bool badgeListenLater: plain && badgeRow.listenLater === true && Roon.prefs.albumListenLater !== false
    readonly property bool badgeBanned: plain && badgeRow.banned === true && Roon.prefs.albumBanned !== false
    readonly property bool badgeQobuz: plain && badgeRow.isQobuz === true && Roon.prefs.albumQobuz !== false
    readonly property bool badgeKkbox: plain && badgeRow.isKkbox === true && Roon.prefs.albumKkbox !== false
    readonly property bool badgeNugs: plain && badgeRow.isShow === true && Roon.prefs.albumNugs !== false
    readonly property bool badgeMqa: plain && badgeRow.isMqa === true && !!Roon.prefs.albumMqa
    readonly property bool badgeLive: plain && badgeRow.isLive === true && !!Roon.prefs.albumLive
    readonly property bool badgeBootleg: plain && badgeRow.isBootleg === true && !!Roon.prefs.albumBootleg
    readonly property bool rowTidal: plain && badgeRow.isTidal === true && Roon.prefs.albumTidal !== false
    readonly property bool rowInLibrary: plain && badgeRow.inLibrary === true && Roon.prefs.albumInLibrary !== false
    readonly property bool rowExplicit: plain && badgeRow.explicit === true && Roon.prefs.albumExplicit !== false
    // "Show album version": the version text follows the format line.
    readonly property string detailText: root.detail + (plain && !!Roon.prefs.albumVersion && !!badgeRow.version ? (root.detail !== "" ? " | " : "") + badgeRow.version : "")
    // Roon's album rating (this profile's, else the editorial one; half stars 0..10, -1 none) and the album Pick: drawn
    // when Customize album display has "Show album rating" / "Show album pick badge" on (both off by default, like Roon).
    // The profile's own stars take the accent, editorial ones stay grey (the row's ratingMine), as in Roon's cell.
    property int rating: -1
    readonly property bool ratingMine: badgeRow.ratingMine !== false
    property bool isPick: false
    readonly property bool showRating: rating > 0 && !!Roon.prefs.albumRating && !circle
    readonly property bool showPick: isPick && !!Roon.prefs.albumPick && !circle
    // The hover Play button exists only where the page wires playClicked to a real play
    // call (an unwired button is a dead control). Artists (circle) never get one.
    property bool playable: false
    // A page's selection mode: the cover carries a check circle (filled when ticked) and the play button stays away. The page
    // decides what a click does (toggle instead of open).
    property bool selecting: false
    property bool ticked: false
    // Right-click / touch long-press: the same menu the ⋯ opens, at the pointer. Set menuKind
    // (track, album, artist, playlist, work) and the item's oid; menuHint is what the row shows.
    property string menuKind
    property string menuOid
    property var menuHint: ({})
    signal contextRequested(real x, real y)
    signal clicked
    // Ctrl+click (desktop) starts a selection with this cover; the page decides.
    property bool selectable: false
    signal selectRequested
    signal playClicked
    // The queue plays from this album.
    readonly property bool playing: plain && !!badgeRow.key && Roon.playing && String(badgeRow.key) === String((Roon.nowPlayingInfo || {}).albumKey || "")
    property bool onAccent: false   // the tile stands on a primary container card
    readonly property color ink: playing || onAccent ? Style.onPrimaryContainer : Style.onSurface
    readonly property color inkDim: playing || onAccent ? Style.onPrimaryContainer : Style.onSurfaceVariant
    readonly property bool active: hover.hovered || surface.visualFocus
    // The hover buttons are made the first time the pointer or the keys come here.
    property bool built: false
    onActiveChanged: if (active) built = true

    implicitWidth: Ui.coverCell
    implicitHeight: cover.height + Style.spacingS + texts.implicitHeight

    TileSurface {
        id: surface
        lit: hover.hovered
        playing: root.playing
        onAccent: root.onAccent
        menuKind: root.menuKind
        menuOid: root.menuOid
        menuHint: root.menuHint
        selectable: root.selectable
        Accessible.name: [root.title, root.subtitle].filter(x => x).join(", ")
        onActivated: root.clicked()
        onSelectRequested: root.selectRequested()
        onContextRequested: (x, y) => root.contextRequested(x, y)
    }
    component Overlay: Loader {
        property bool shown: false
        active: root.built
        anchors.margins: Style.spacingS
        opacity: shown ? 1 : 0
        visible: opacity > 0
        scale: shown || Style.reduceMotion ? 1 : 0.8
        Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveFastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveFastEffects } }
        Behavior on scale { NumberAnimation { duration: Style.expressiveDurations.expressiveFastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveFastEffects } }
    }
    // The art's place, which stays while a press draws the art in.
    Item {
        id: cover
        readonly property real radius: Style.cornerRadiusL
        width: parent.width
        height: width
        CoverArt {
            anchors.fill: parent
            anchors.margins: surface.drawIn
            radius: cover.radius
            imageKey: root.imageKey
            circle: root.circle
            placeholderIcon: root.circle ? "person" : "album"
            placeholderText: root.circle ? Ui.initials(root.title) : ""
        }
        Overlay {
            anchors.right: parent.right   // bottom-left is the badges' corner
            anchors.bottom: parent.bottom
            shown: root.active && root.playable && !root.circle && !root.selecting
            sourceComponent: LoomIconButton {
                buttonSize: Style.buttonHeightS
                variant: "filled"
                iconName: "play_arrow"
                iconFilled: true
                tooltipText: "Play now"
                onClicked: root.playClicked()
            }
        }
        Overlay {
            anchors.right: parent.right
            anchors.top: parent.top
            shown: root.active && surface.hasMenu && !root.selecting && !Ui.compact
            sourceComponent: LoomIconButton {
                buttonSize: Style.buttonHeightXS
                iconSize: Style.iconSizeMedium
                variant: "tonal"
                iconName: "more_vert"
                tooltipText: "More"
                onClicked: { const p = mapToItem(surface, 0, height); surface.openMenu(p.x, p.y); }
            }
        }
        Rectangle {
            visible: root.playing && !root.selecting && !(root.active && root.playable)
            anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Style.spacingS
            width: Style.buttonHeightXS; height: width; radius: width / 2
            color: Style.primary
            NowPlayingBars { anchors.centerIn: parent; color: Style.onPrimary }
        }
    }
    Rectangle {
        visible: root.selecting
        z: 6
        x: -3; y: -3; width: root.width + 6; height: cover.height + 6
        radius: (root.circle ? width / 2 : cover.radius) + 3
        color: "transparent"; border.width: root.ticked ? 3 : 0; border.color: Style.primary
        Rectangle {
            anchors.left: parent.left; anchors.top: parent.top; anchors.margins: Style.spacingS + 3
            width: 28; height: 28; radius: 14
            color: root.ticked ? Style.primary : Style.withAlpha(Style.chipSurfaceNested, 0.92)
            border.width: root.ticked ? 0 : 2; border.color: Style.onSurfaceVariant
            DIcon { anchors.centerIn: parent; visible: root.ticked; name: "check"; size: Style.iconSizeSmall; weight: 600; color: Style.onPrimary }
        }
    }
    ExplicitBadge {
        visible: (root.explicitContent && Roon.prefs.albumExplicit !== false && !root.circle) || root.rowExplicit
        anchors.left: cover.left
        anchors.top: cover.top
        anchors.margins: Style.spacingS
    }
    // The Pick badge sits in the top-right corner (the explicit badge has the top-left).
    Rectangle {
        visible: root.showPick && !(root.active && surface.hasMenu)
        anchors.right: cover.right
        anchors.top: cover.top
        anchors.margins: Style.spacingS
        width: 28; height: 28; radius: 14
        color: Style.withAlpha(Style.chipSurfaceNested, 0.92)
        Accessible.name: "Pick"
        DIcon { anchors.centerIn: parent; name: "workspace_premium"; filled: true; size: Style.iconSizeSmall; color: Style.tertiary }
    }
    // The badges wrap inside the cover (a narrow phone cell holds fewer pills per line).
    Flow {
        anchors.left: cover.left
        anchors.bottom: cover.bottom
        anchors.margins: Style.spacingS
        width: cover.width - Style.spacingS * 2
        spacing: Style.spacingXS
        Rectangle {
            visible: (root.tidal && Roon.prefs.albumTidal !== false && !root.circle) || root.rowTidal
            width: 24; height: 24; radius: 12
            color: Style.secondaryContainer
            TidalMark { anchors.centerIn: parent; size: 14 }
        }
        Rectangle {
            visible: (root.inLibrary && Roon.prefs.albumInLibrary !== false && !root.circle) || root.rowInLibrary
            width: 24; height: 24; radius: 12
            color: Style.secondaryContainer
            DIcon { anchors.centerIn: parent; name: "library_music"; size: Style.iconSizeSmall; color: Style.onSecondaryContainer }
        }
        Rectangle {
            visible: root.badgeFavorite
            width: 24; height: 24; radius: 12
            color: Style.secondaryContainer
            Accessible.name: "Favorite"
            DIcon { anchors.centerIn: parent; name: "favorite"; filled: true; size: Style.iconSizeSmall; color: Style.error }
        }
        Rectangle {
            visible: root.badgeListenLater
            width: 24; height: 24; radius: 12
            color: Style.secondaryContainer
            Accessible.name: "Listen Later"
            DIcon { anchors.centerIn: parent; name: "schedule"; size: Style.iconSizeSmall; color: Style.onSecondaryContainer }
        }
        Rectangle {
            visible: root.badgeBanned
            width: 24; height: 24; radius: 12
            color: Style.secondaryContainer
            Accessible.name: "Banned"
            DIcon { anchors.centerIn: parent; name: "block"; size: Style.iconSizeSmall; color: Style.error }
        }
        Repeater {
            // Service and kind marks: a short label in a pill (Roon draws its own artwork for each).
            model: [
                { on: root.badgeQobuz, label: "Qobuz" }, { on: root.badgeKkbox, label: "KKBOX" }, { on: root.badgeNugs, label: "nugs" },
                { on: root.badgeMqa, label: "MQA" }, { on: root.badgeLive, label: "Live" }, { on: root.badgeBootleg, label: "Bootleg" }
            ].filter(b => b.on)
            delegate: Rectangle {
                required property var modelData
                height: 24; width: pillText.implicitWidth + Style.spacingM * 2; radius: 12
                color: Style.secondaryContainer
                LineText { id: pillText; anchors.centerIn: parent; text: parent.modelData.label; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.onSecondaryContainer }
            }
        }
        Rectangle {
            visible: root.compilation && !!Roon.prefs.albumCompilation && !root.circle
            width: 24; height: 24; radius: 12
            color: Style.secondaryContainer
            DIcon { anchors.centerIn: parent; name: "groups"; size: Style.iconSizeSmall; color: Style.onSecondaryContainer }
        }
    }

    // Text in a Column: hidden lines take no space and no Text gets an explicit
    // height (an elided Text with a set height feeds it back into implicitHeight).
    Column {
        id: texts
        anchors.top: cover.bottom
        anchors.topMargin: Style.spacingS
        width: parent.width
        LineText {
            width: parent.width
            text: root.overline
            visible: root.overline !== ""
            color: root.inkDim
            font.pixelSize: Style.fontSizeSmall
        }
        LineText {
            width: parent.width
            text: root.title
            font.weight: Style.fontWeightMedium
            color: root.ink
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
        LineText {
            width: parent.width
            text: root.subtitle
            visible: root.subtitle !== ""
            color: root.inkDim
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
        LineText {
            width: parent.width
            text: root.detailText
            visible: root.detailText !== ""
            color: root.inkDim
            font.pixelSize: Style.fontSizeSmall
        }
        // Roon's album stars, read-only (rate from the album page).
        StarRating {
            visible: root.showRating
            height: visible ? implicitHeight : 0
            value: root.rating
            editable: false
            muted: !root.ratingMine
            starSize: 14
        }
    }
    HoverHandler { id: hover; margin: Style.spacingS }
}
