import QtQuick
import Loom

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
    // Keyboard: Tab reaches the cell, Enter or Space opens it, Menu / Shift+F10 asks for its menu.
    activeFocusOnTab: true
    Keys.onPressed: ev => {
        if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.clicked(); ev.accepted = true; }
        else if (ev.key === Qt.Key_Menu || (ev.key === Qt.Key_F10 && (ev.modifiers & Qt.ShiftModifier))) {
            ctx.requested(cover.width / 2, cover.height / 2); ev.accepted = true;
        }
    }
    Rectangle {
        visible: root.activeFocus
        z: 5
        x: -3; y: -3; width: root.width + 6; height: cover.height + 6
        radius: (root.circle ? width / 2 : cover.radius) + 3
        color: "transparent"; border.width: 2; border.color: Theme.primary
    }

    implicitWidth: Ui.coverCell
    implicitHeight: cover.height + Ui.spacingS + texts.implicitHeight

    // The click target sits under the content: buttons and links on top take their own
    // clicks (a root TapHandler would fire for them too).
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => { if (!ctx.consumeClick()) { if (root.selectable && (mouse.modifiers & Qt.ControlModifier)) root.selectRequested(); else root.clicked(); } }
    }
    ContextTap {
        id: ctx
        onRequested: (x, y) => {
            root.contextRequested(x, y);
            if (root.menuKind !== "")
                Ui.contextMenu(root.menuKind, root.menuOid, root, x, y, root.menuHint);
        }
    }
    CoverArt {
        id: cover
        width: parent.width
        height: width
        imageKey: root.imageKey
        circle: root.circle
        placeholderIcon: root.circle ? "person" : "album"
        placeholderText: root.circle ? Ui.initials(root.title) : ""
        // Hover is a state layer, not motion: nothing moves or resizes under the pointer.
        Rectangle {
            anchors.fill: parent
            radius: root.circle ? width / 2 : cover.radius
            color: Theme.onSurface
            opacity: hover.hovered ? Ui.hoverOpacity : 0
            Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
        }

        DIconButton {
            anchors.right: parent.right   // bottom-left is the badges' corner
            anchors.bottom: parent.bottom
            anchors.margins: Ui.spacingS
            variant: "filled"
            icon: "play_arrow"
            iconFilled: true
            tooltip: "Play now"
            visible: hover.hovered && root.playable && !root.circle && !root.selecting
            onClicked: root.playClicked()
        }
    }
    Rectangle {
        visible: root.selecting
        z: 6
        x: -3; y: -3; width: root.width + 6; height: cover.height + 6
        radius: (root.circle ? width / 2 : cover.radius) + 3
        color: "transparent"; border.width: root.ticked ? 3 : 0; border.color: Theme.primary
        Rectangle {
            anchors.left: parent.left; anchors.top: parent.top; anchors.margins: Ui.spacingS + 3
            width: 28; height: 28; radius: 14
            color: root.ticked ? Theme.primary : Theme.withAlpha(Theme.surfaceContainerHighest, 0.92)
            border.width: root.ticked ? 0 : 2; border.color: Theme.onSurfaceVariant
            DIcon { anchors.centerIn: parent; visible: root.ticked; name: "check"; size: Ui.iconSizeSmall; weight: 600; color: Theme.onPrimary }
        }
    }
    ExplicitBadge {
        visible: (root.explicitContent && Roon.prefs.albumExplicit !== false && !root.circle) || root.rowExplicit
        anchors.left: cover.left
        anchors.top: cover.top
        anchors.margins: Ui.spacingS
    }
    // The Pick badge sits in the top-right corner (the explicit badge has the top-left).
    Rectangle {
        visible: root.showPick
        anchors.right: cover.right
        anchors.top: cover.top
        anchors.margins: Ui.spacingS
        width: 28; height: 28; radius: 14
        color: Theme.withAlpha(Theme.surfaceContainerHighest, 0.92)
        Accessible.name: "Pick"
        DIcon { anchors.centerIn: parent; name: "workspace_premium"; filled: true; size: Ui.iconSizeSmall; color: Theme.tertiary }
    }
    // The badges wrap inside the cover (a narrow phone cell holds fewer pills per line).
    Flow {
        anchors.left: cover.left
        anchors.bottom: cover.bottom
        anchors.margins: Ui.spacingS
        width: cover.width - Ui.spacingS * 2
        spacing: Ui.spacingXS
        Rectangle {
            visible: (root.tidal && Roon.prefs.albumTidal !== false && !root.circle) || root.rowTidal
            width: 24; height: 24; radius: 12
            color: Theme.secondaryContainer
            TidalMark { anchors.centerIn: parent; size: 14 }
        }
        Rectangle {
            visible: (root.inLibrary && Roon.prefs.albumInLibrary !== false && !root.circle) || root.rowInLibrary
            width: 24; height: 24; radius: 12
            color: Theme.secondaryContainer
            DIcon { anchors.centerIn: parent; name: "library_music"; size: Ui.iconSizeSmall; color: Theme.onSecondaryContainer }
        }
        Rectangle {
            visible: root.badgeFavorite
            width: 24; height: 24; radius: 12
            color: Theme.secondaryContainer
            Accessible.name: "Favorite"
            DIcon { anchors.centerIn: parent; name: "favorite"; filled: true; size: Ui.iconSizeSmall; color: Theme.error }
        }
        Rectangle {
            visible: root.badgeListenLater
            width: 24; height: 24; radius: 12
            color: Theme.secondaryContainer
            Accessible.name: "Listen Later"
            DIcon { anchors.centerIn: parent; name: "schedule"; size: Ui.iconSizeSmall; color: Theme.onSecondaryContainer }
        }
        Rectangle {
            visible: root.badgeBanned
            width: 24; height: 24; radius: 12
            color: Theme.secondaryContainer
            Accessible.name: "Banned"
            DIcon { anchors.centerIn: parent; name: "block"; size: Ui.iconSizeSmall; color: Theme.error }
        }
        Repeater {
            // Service and kind marks: a short label in a pill (Roon draws its own artwork for each).
            model: [
                { on: root.badgeQobuz, label: "Qobuz" }, { on: root.badgeKkbox, label: "KKBOX" }, { on: root.badgeNugs, label: "nugs" },
                { on: root.badgeMqa, label: "MQA" }, { on: root.badgeLive, label: "Live" }, { on: root.badgeBootleg, label: "Bootleg" }
            ].filter(b => b.on)
            delegate: Rectangle {
                required property var modelData
                height: 24; width: pillText.implicitWidth + Ui.spacingM * 2; radius: 12
                color: Theme.secondaryContainer
                StyledText { id: pillText; anchors.centerIn: parent; text: parent.modelData.label; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSecondaryContainer }
            }
        }
        Rectangle {
            visible: root.compilation && !!Roon.prefs.albumCompilation && !root.circle
            width: 24; height: 24; radius: 12
            color: Theme.secondaryContainer
            DIcon { anchors.centerIn: parent; name: "groups"; size: Ui.iconSizeSmall; color: Theme.onSecondaryContainer }
        }
    }

    // Text in a Column: hidden lines take no space and no Text gets an explicit
    // height (an elided Text with a set height feeds it back into implicitHeight).
    Column {
        id: texts
        anchors.top: cover.bottom
        anchors.topMargin: Ui.spacingS
        width: parent.width
        StyledText {
            width: parent.width
            text: root.overline
            visible: root.overline !== ""
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
        }
        StyledText {
            width: parent.width
            text: root.title
            font.weight: Ui.fontWeightMedium
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
        StyledText {
            width: parent.width
            text: root.subtitle
            visible: root.subtitle !== ""
            color: Theme.onSurfaceVariant
            horizontalAlignment: root.circle ? Text.AlignHCenter : Text.AlignLeft
        }
        StyledText {
            width: parent.width
            text: root.detailText
            visible: root.detailText !== ""
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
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
    HoverHandler { id: hover }
}
