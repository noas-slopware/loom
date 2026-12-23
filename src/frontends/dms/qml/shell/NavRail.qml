import QtQuick
import QtQuick.Controls.Basic
import Loom

// M3 Expressive navigation rail, standing in for Roon's sidebar. Same
// destinations and sections as Roon (docs/roon-app-reference.md); expanded
// 248 wide, collapsed 96 with icon + label, a Search FAB on top.
Item {
    id: root
    property string currentPage
    property bool expanded: true
    // Compact windows: shown as a modal navigation drawer with its own surface.
    property bool modal: false
    signal openPlaylist(string oid)
    signal newPlaylist
    signal newSmartPlaylist
    signal navigateTo(string page)
    signal search
    signal toggle
    // Roon's sidebar bottom bar (home.broo:4842-4930): forward, background work, notifications, bookmarks, settings, profile, More.
    property bool canForward: false
    signal forward
    signal openSettings
    signal openAlerts
    signal openNotifications
    signal showMenu(string which, var anchorItem)

    // Expand/collapse: everything inside is laid out for the target width at once
    // (layoutWidth), and only the rail's visible width moves, clipped, so items never squeeze
    // or slide sideways mid-way. The width (which the page pane follows) eases without
    // overshoot, so the pane edge doesn't bounce past where it ends.
    readonly property real layoutWidth: expanded ? 248 : 96
    width: layoutWidth
    clip: true
    Behavior on width { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel } }

    // The active destination is scrolled into view when the page changes (or the rail
    // switches mode), e.g. My Live Radio below the fold.
    function revealActive() {
        for (let i = 0; i < col.children.length; i++) {
            const it = col.children[i];
            if (it.active === true && it.visible) {
                const top = it.y + col.y, bottom = top + it.height;
                if (top < flick.contentY)
                    flick.contentY = Math.max(0, top - Ui.spacingS);
                else if (bottom > flick.contentY + flick.height)
                    flick.contentY = Math.min(flick.contentHeight - flick.height, bottom - flick.height + Ui.spacingS);
                return;
            }
        }
    }
    onCurrentPageChanged: Qt.callLater(revealActive)
    onExpandedChanged: Qt.callLater(revealActive)

    component SectionLabel: StyledText {
        visible: root.expanded
        height: visible ? implicitHeight : 0
        leftPadding: Ui.spacingL
        topPadding: Ui.spacingL
        bottomPadding: Ui.spacingXS
        font.pixelSize: Ui.fontSizeSmall
        font.weight: Ui.fontWeightMedium
        color: Theme.onSurfaceVariant
    }
    component Divider: Rectangle {
        visible: !root.expanded
        width: 40
        height: visible ? 1 : 0
        anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
        color: Theme.outlineVariant
    }

    Rectangle {
        visible: root.modal
        anchors.fill: parent
        anchors.topMargin: Ui.spacingM
        anchors.bottomMargin: Ui.spacingM
        anchors.rightMargin: Ui.spacingM
        radius: Theme.radius("xl")
        color: Theme.surfaceContainerLow
    }
    Column {
        id: top
        width: root.layoutWidth
        topPadding: Ui.spacingM
        spacing: Ui.spacingM

        Item {
            width: parent.width
            height: 48
            DIconButton {
                id: menuButton
                // Expanded: centred on the item icons' column (x 40), like the FAB's icon.
                x: root.expanded ? Ui.spacingM + 16 + Ui.iconSize / 2 - width / 2 : (parent.width - width) / 2
                anchors.verticalCenter: parent.verticalCenter
                icon: root.expanded ? "menu_open" : "menu"
                tooltip: "Navigation\tCtrl+\\"
                onClicked: root.toggle()
            }
            StyledText {
                visible: root.expanded
                anchors.left: menuButton.right
                anchors.leftMargin: Ui.spacingXS
                anchors.verticalCenter: parent.verticalCenter
                text: Roon.arcMode ? "Loom ARC" : "Loom"
                font.family: Theme.displayFontFamily
                font.pixelSize: 28
                renderType: Text.QtRendering
                // Roon's sidebar header: a click scrolls the sidebar back to the top.
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: flick.contentY = 0 }
            }
        }

        // Extended FAB (tonal) for search; collapses to a plain 56 FAB.
        Rectangle {
            id: fab
            x: root.expanded ? Ui.spacingM : (parent.width - width) / 2
            width: root.expanded ? fabRow.implicitWidth + Ui.spacingL * 2 : 56
            height: 56
            radius: Theme.radius("l")
            color: Theme.primaryContainer
            activeFocusOnTab: true
            Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.search(); ev.accepted = true; } }
            Rectangle { visible: fab.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: Theme.radius("l") + 3; color: "transparent"; border.width: 2; border.color: Theme.primary }
            // Icon at 16, label 8 after it: the same columns as the rail items below.
            Row {
                id: fabRow
                anchors.centerIn: parent
                spacing: Ui.spacingS
                DIcon { name: "search"; color: Theme.onPrimaryContainer; anchors.verticalCenter: parent.verticalCenter }
                StyledText {
                    visible: root.expanded
                    text: "Search"
                    font.weight: Ui.fontWeightMedium
                    color: Theme.onPrimaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            StateLayer { stateColor: Theme.onPrimaryContainer; hovered: fabMouse.containsMouse; pressed: fabMouse.pressed }
            MouseArea { id: fabMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.search() }
            Loader { active: fabMouse.containsMouse && !fabMouse.pressed; sourceComponent: Item { DTooltip { target: fab; text: "Search\tCtrl+F" } } }
        }
    }

    Flickable {
        id: flick
        anchors.top: top.bottom
        anchors.topMargin: Ui.spacingS
        anchors.bottom: bottomBar.visible ? bottomBar.top : parent.bottom
        width: root.layoutWidth
        contentHeight: col.height + Ui.spacingL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        SmoothWheel {}

        Column {
            id: col
            x: root.expanded ? Ui.spacingM : 0
            width: parent.width - x * 2
            spacing: root.expanded ? 0 : 4

            SectionLabel { text: "Browse" }
            RailItem { expanded: root.expanded; icon: "home"; text: "Home"; active: root.currentPage === "home"; onClicked: root.navigateTo("home") }
            RailItem { expanded: root.expanded; icon: "category"; text: "Genres"; active: root.currentPage === "genres"; onClicked: root.navigateTo("genres") }
            // Signed-in streaming services, as in Roon's Browse section.
            Repeater {
                model: Roon.services
                delegate: RailItem {
                    required property var modelData
                    expanded: root.expanded
                    icon: "stream"
                    text: modelData.name
                    active: root.currentPage === "service:" + modelData.id
                    onClicked: root.navigateTo("service:" + modelData.id)
                }
            }
            RailItem { expanded: root.expanded; icon: "radio"; text: "Live Radio"; active: root.currentPage === "liveradio"; onClicked: root.navigateTo("liveradio") }
            RailItem { expanded: root.expanded; icon: "schedule"; text: "Listen Later"; active: root.currentPage === "listenlater"; onClicked: root.navigateTo("listenlater") }
            RailItem { expanded: root.expanded; icon: "sell"; text: "Tags"; active: root.currentPage === "tags" || root.currentPage === "tag"; onClicked: root.navigateTo("tags") }
            RailItem { visible: Roon.features.history; expanded: root.expanded; icon: "history"; text: "History"; active: root.currentPage === "history"; onClicked: root.navigateTo("history") }
            RailItem { visible: Roon.features.arcOffline; expanded: root.expanded; icon: "download"; text: "Downloads"; active: root.currentPage === "downloads" || root.currentPage === "smartdownloads"; onClicked: root.navigateTo("downloads") }

            Divider {}
            SectionLabel { text: "My Library" }
            RailItem { expanded: root.expanded; icon: "album"; text: "Albums"; active: root.currentPage === "albums"; onClicked: root.navigateTo("albums") }
            RailItem { expanded: root.expanded; icon: "person"; text: "Artists"; active: root.currentPage === "artists"; onClicked: root.navigateTo("artists") }
            RailItem { expanded: root.expanded; icon: "music_note"; text: "Tracks"; active: root.currentPage === "tracks"; onClicked: root.navigateTo("tracks") }
            RailItem { expanded: root.expanded; icon: "piano"; text: "Composers"; active: root.currentPage === "composers"; onClicked: root.navigateTo("composers") }
            RailItem { expanded: root.expanded; icon: "library_music"; text: "Compositions"; active: root.currentPage === "compositions"; onClicked: root.navigateTo("compositions") }
            RailItem { expanded: root.expanded; icon: "podcasts"; text: "My Live Radio"; active: root.currentPage === "myliveradio"; onClicked: root.navigateTo("myliveradio") }
            RailItem { expanded: root.expanded; icon: "folder"; text: "Folders"; active: root.currentPage === "folders"; onClicked: root.navigateTo("folders") }

            Divider {}
            // Roon's "PLAYLISTS >" header: the label opens My Playlists, "+" is the New menu,
            // "⋯" the rail list's own sort (Roon keeps it apart from the page's).
            Item {
                width: parent.width
                height: root.expanded && Roon.playlistsInRail ? 44 : 0
                visible: root.expanded && Roon.playlistsInRail
                Item {
                    // Label and buttons share one centre line below the section gap.
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 32
                    // "PLAYLISTS >": label and chevron are one link, like Roon's.
                    Item {
                        id: plLink
                        height: parent.height
                        width: plLinkRow.width
                        readonly property color tint: plLinkMouse.containsMouse ? Theme.primary : Theme.onSurfaceVariant
                        Row {
                            id: plLinkRow
                            height: parent.height
                            leftPadding: Ui.spacingL
                            StyledText {
                                id: plLabel
                                height: parent.height
                                verticalAlignment: Text.AlignVCenter
                                text: "Playlists"
                                font.pixelSize: Ui.fontSizeSmall
                                font.weight: Ui.fontWeightMedium
                                color: plLink.tint
                            }
                            DIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "chevron_right"
                                size: Ui.iconSizeSmall
                                color: plLink.tint
                            }
                        }
                        MouseArea {
                            id: plLinkMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.navigateTo("playlists")
                        }
                    }
                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        DIconButton {
                            id: plAdd
                            icon: "add"; iconSize: Ui.iconSizeMedium; buttonSize: 32
                            tooltip: "New"
                            onClicked: root.openMenu(plAddMenu, plAdd)
                        }
                        DIconButton {
                            id: plMoreButton
                            icon: "more_horiz"; iconSize: Ui.iconSizeMedium; buttonSize: 32
                            tooltip: "Sort"
                            onClicked: root.openMenu(plSortMenu, plMoreButton)
                        }
                    }
                }
            }
            RailItem {
                visible: !root.expanded && Roon.playlistsInRail
                expanded: false
                icon: "queue_music"
                text: "Playlists"
                active: root.currentPage === "playlists"
                onClicked: root.navigateTo("playlists")
            }
            Repeater {
                model: root.expanded && Roon.playlistsInRail ? Roon.railPlaylists : null
                delegate: RailItem {
                    required property string title
                    required property bool smart
                    required property string oid
                    expanded: true
                    onClicked: root.openPlaylist(oid)
                    icon: smart ? "auto_awesome_motion" : "queue_music"
                    text: title
                    smart: smart
                }
            }
            // Roon's bottom row while full screen (sidebar_exit_fullscreen).
            Divider { visible: root.fullScreen }
            RailItem { visible: root.fullScreen; expanded: root.expanded; icon: "fullscreen_exit"; text: "Exit full screen"; onClicked: root.exitFullScreen() }
        }
    }
    // The bottom bar: shown while the rail is expanded (the collapsed rail has no room for seven buttons).
    readonly property bool working: !!Roon.alerts.working || !!Roon.exportRun.running
    Rectangle {
        id: bottomBar
        visible: root.expanded
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: root.layoutWidth
        height: 52
        color: "transparent"
        Rectangle { anchors.top: parent.top; width: parent.width - Ui.spacingXL; x: Ui.spacingM; height: 1; color: Theme.outlineVariant }
        Row {
            anchors.centerIn: parent
            spacing: 0
            DIconButton { icon: "arrow_forward"; tooltip: "Forward"; buttonSize: 36; iconSize: Ui.iconSizeMedium; enabled: root.canForward; onClicked: root.forward() }
            DIconButton {
                visible: (Roon.alerts.total || 0) > 0 || root.working
                icon: (Roon.alerts.count || 0) > 0 ? "warning" : "sync"
                iconColor: (Roon.alerts.count || 0) > 0 ? Theme.error : Theme.onSurfaceVariant
                tooltip: (Roon.alerts.count || 0) > 0 ? "Alerts" : "Background work"
                buttonSize: 36; iconSize: Ui.iconSizeMedium
                onClicked: root.openAlerts()
            }
            DIconButton { visible: !!Roon.coreMessages.hasMessages; icon: "notifications"; tooltip: "Notifications"; buttonSize: 36; iconSize: Ui.iconSizeMedium; onClicked: root.openNotifications() }
            DIconButton { id: bbBookmarks; visible: Roon.features.bookmarks; icon: "bookmark"; tooltip: "Bookmarks"; buttonSize: 36; iconSize: Ui.iconSizeMedium; onClicked: root.showMenu("bookmarks", bbBookmarks) }
            DIconButton { icon: "settings"; tooltip: "Settings"; buttonSize: 36; iconSize: Ui.iconSizeMedium; onClicked: root.openSettings() }
            // The profile's picture (Roon's sidebar avatar), in the same box as the buttons beside it.
            DIconButton {
                id: bbProfile
                readonly property var me: (Roon.profiles || []).find(p => p.id === Roon.profileId) || null
                icon: "account_circle"; imageKey: me ? me.image || "" : ""; tooltip: me ? me.name : "Profile"
                buttonSize: 36; iconSize: Ui.iconSizeMedium
                onClicked: root.showMenu("profile", bbProfile)
            }
            DIconButton { id: bbMore; icon: "more_horiz"; tooltip: "More"; buttonSize: 36; iconSize: Ui.iconSizeMedium; onClicked: root.showMenu("more", bbMore) }
        }
    }
    property bool fullScreen: false
    signal exitFullScreen

    readonly property var playlistSort: Roon.railPlaylistsSort
    // Screenshot hook (Main.playlistHook): "add" or "sort".
    function openPlaylistMenu(which) {
        if (which === "add") plAdd.clicked();
        else plMoreButton.clicked();
    }
    function openMenu(menu, button) {
        // Right edge under the button's right edge; the popup's margins keep it in the window.
        const p = button.mapToItem(root, button.width, button.height + Ui.spacingXS);
        menu.x = Math.max(Ui.spacingS, p.x - menu.width);
        menu.y = p.y;
        menu.open();
    }
    DMenu {
        id: plAddMenu
        // Roon's rail "+": New Playlist, New Smart Playlist.
        items: [{ text: "New Playlist", icon: "playlist_add", action: "playlist" }]
            .concat(Roon.features.smartPlaylists ? [{ text: "New Smart Playlist", icon: "auto_awesome_motion", action: "smart" }] : [])
        onTriggered: action => { if (action === "playlist") root.newPlaylist(); else if (action === "smart") root.newSmartPlaylist(); }
    }
    DMenu {
        id: plSortMenu
        readonly property var names: ({ name: "Name", tracks: "Track count", length: "Length", modified: "Date modified" })
        items: [{ text: "Sort by", header: true }].concat(["name", "tracks", "length", "modified"].map(k => ({
            text: names[k], action: k, checked: root.playlistSort.key === k,
            trailingIcon: root.playlistSort.key === k ? (root.playlistSort.ascending ? "arrow_upward" : "arrow_downward") : ""
        })))
        onTriggered: key => Roon.sortPlaylists("rail", key)
    }
}
