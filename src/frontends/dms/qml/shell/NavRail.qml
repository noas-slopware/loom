import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// The navigation rail in dux-music's look, with Roon's sidebar in it: the same destinations and sections in the same order
// (docs/roon-app-reference.md), the playlists, and Settings apart at the bottom. Its menu button is the header's.
Item {
    id: root
    property string currentPage
    property bool expanded: true
    // Compact windows: a navigation drawer over the page, with a surface of its own.
    property bool modal: false
    property bool fullScreen: false
    signal openPlaylist(string oid)
    signal newPlaylist
    signal newSmartPlaylist
    signal navigateTo(string page)
    signal exitFullScreen

    // 0 narrow, 1 wide: everything in the rail follows it frame by frame, and so does the page beside it.
    property real expansion: expanded || modal ? 1 : 0
    Behavior on expansion {
        enabled: !root.modal && !Style.reduceMotion
        NumberAnimation { duration: Ui.moveLarge; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curves.emphasized }
    }
    readonly property bool wide: expansion > 0
    width: Style.navigationRailWidth + (Ui.sidebarWidth - Style.navigationRailWidth) * expansion
    clip: true

    // The narrow rail labels its icons while all of them fit; by the counts alone, so it can't flip back and forth.
    readonly property int entryCount: 12 + (Roon.services || []).length + (Roon.features.history ? 1 : 0) + (Roon.features.arcOffline ? 1 : 0) + (Roon.playlistsInRail ? 1 : 0)
    readonly property bool labelled: entryCount * (settings.labelledHeight + col.spacing) + Style.spacingM * 2 <= height - settings.labelledHeight - Style.spacingM

    // The active destination is scrolled into view when the page changes or the rail switches mode.
    function revealActive() {
        for (const it of col.children) {
            if (it.active !== true || !it.visible)
                continue;
            if (it.y < flick.contentY)
                flick.contentY = Math.max(0, it.y - Style.spacingS);
            else if (it.y + it.height > flick.contentY + flick.height)
                flick.contentY = Math.min(flick.contentHeight - flick.height, it.y + it.height - flick.height + Style.spacingS);
            return;
        }
    }
    onCurrentPageChanged: Qt.callLater(revealActive)
    onExpansionChanged: if (expansion === 0 || expansion === 1) Qt.callLater(revealActive)

    // Up and Down go from entry to entry, Tab leaves them one by one as everywhere.
    function step(forward) {
        const at = Window.activeFocusItem;
        const next = at ? at.nextItemInFocusChain(forward) : null;
        for (let p = next; p; p = p.parent)
            if (p === root) { next.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason); return; }
    }
    Keys.onDownPressed: step(true)
    Keys.onUpPressed: step(false)

    component Entry: RailItem {
        expansion: root.expansion
        labelled: root.labelled
    }
    // A section's name in the wide rail, a line in the narrow one.
    component Section: Item {
        property string text
        property bool line: true
        width: col.width
        height: Style.spacingM + (Style.buttonHeightS - Style.spacingM) * root.expansion
        Rectangle {
            visible: parent.line && root.expansion < 1
            opacity: 1 - root.expansion
            anchors.centerIn: parent
            width: Style.buttonHeightS
            height: Style.dividerWidth
            color: Style.outlineVariant
        }
        LineText {
            visible: root.wide
            opacity: root.expansion
            x: Style.spacingXL + Style.spacingXS
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Style.spacingXS
            text: parent.text
            font.pixelSize: Style.fontSizeSmall
            font.weight: Style.fontWeightMedium
            color: Ui.windowText
        }
    }

    Rectangle {
        visible: root.modal
        anchors.fill: parent
        topRightRadius: Style.cornerRadiusXL
        bottomRightRadius: Style.cornerRadiusXL
        color: Style.hostChipSurface
        MouseArea { anchors.fill: parent }   // the page under it gets no clicks
    }
    DFlickable {
        id: flick
        anchors.top: parent.top
        anchors.topMargin: root.modal ? Style.spacingM : 0
        anchors.bottom: bottom.top
        width: root.width
        contentWidth: width
        contentHeight: col.height
        showScrollBar: false
        clip: true

        Column {
            id: col
            width: root.width
            spacing: Style.spacingXXS
            bottomPadding: Style.spacingS

            Section { text: "Browse"; line: false; visible: root.wide }
            Entry { iconName: "home"; text: "Home"; active: root.currentPage === "home"; onClicked: root.navigateTo("home") }
            Entry { iconName: "category"; text: "Genres"; active: root.currentPage === "genres"; onClicked: root.navigateTo("genres") }
            // Signed-in streaming services, as in Roon's Browse section.
            Repeater {
                model: Roon.services
                delegate: Entry {
                    required property var modelData
                    iconName: "stream"
                    text: modelData.name
                    active: root.currentPage === "service:" + modelData.id
                    onClicked: root.navigateTo("service:" + modelData.id)
                }
            }
            Entry { iconName: "radio"; text: "Live Radio"; active: root.currentPage === "liveradio"; onClicked: root.navigateTo("liveradio") }
            Entry { iconName: "schedule"; text: "Listen Later"; active: root.currentPage === "listenlater"; onClicked: root.navigateTo("listenlater") }
            Entry { iconName: "sell"; text: "Tags"; active: root.currentPage === "tags" || root.currentPage === "tag"; onClicked: root.navigateTo("tags") }
            Entry { visible: Roon.features.history; iconName: "history"; text: "History"; active: root.currentPage === "history"; onClicked: root.navigateTo("history") }
            Entry { visible: Roon.features.arcOffline; iconName: "download"; text: "Downloads"; active: root.currentPage === "downloads" || root.currentPage === "smartdownloads"; onClicked: root.navigateTo("downloads") }

            Section { text: "My Library" }
            Entry { iconName: "album"; text: "Albums"; active: root.currentPage === "albums"; onClicked: root.navigateTo("albums") }
            Entry { iconName: "person"; text: "Artists"; active: root.currentPage === "artists"; onClicked: root.navigateTo("artists") }
            Entry { iconName: "music_note"; text: "Tracks"; active: root.currentPage === "tracks"; onClicked: root.navigateTo("tracks") }
            Entry { iconName: "piano"; text: "Composers"; active: root.currentPage === "composers"; onClicked: root.navigateTo("composers") }
            Entry { iconName: "library_music"; text: "Compositions"; active: root.currentPage === "compositions"; onClicked: root.navigateTo("compositions") }
            Entry { iconName: "podcasts"; text: "My Live Radio"; active: root.currentPage === "myliveradio"; onClicked: root.navigateTo("myliveradio") }
            Entry { iconName: "folder"; text: "Folders"; active: root.currentPage === "folders"; onClicked: root.navigateTo("folders") }

            Section { visible: !root.wide && Roon.playlistsInRail }
            // Roon's "PLAYLISTS >" header: the label opens My Playlists, "+" is the New menu,
            // "⋯" the rail list's own sort (Roon keeps it apart from the page's).
            Item {
                width: parent.width
                height: 44 * root.expansion
                opacity: root.expansion
                visible: root.wide && Roon.playlistsInRail
                clip: root.expansion < 1
                Item {
                    // Label and buttons share one centre line below the section gap.
                    x: Style.spacingM
                    width: Ui.sidebarWidth - x * 2
                    anchors.bottom: parent.bottom
                    height: 32
                    // "PLAYLISTS >": label and chevron are one link, like Roon's.
                    Item {
                        id: plLink
                        height: parent.height
                        width: plLinkRow.width
                        readonly property color tint: plLinkMouse.containsMouse ? Style.primary : Ui.windowText
                        Row {
                            id: plLinkRow
                            height: parent.height
                            leftPadding: Style.spacingL
                            LineText {
                                id: plLabel
                                height: parent.height
                                verticalAlignment: Text.AlignVCenter
                                text: "Playlists"
                                font.pixelSize: Style.fontSizeSmall
                                font.weight: Style.fontWeightMedium
                                color: plLink.tint
                            }
                            DIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "chevron_right"
                                size: Style.iconSizeSmall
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
                        LoomIconButton {
                            id: plAdd
                            iconName: "add"; iconSize: Style.iconSizeMedium; buttonSize: 32
                            tooltipText: "New"
                            onClicked: root.openMenu(plAddMenu, plAdd)
                        }
                        LoomIconButton {
                            id: plMoreButton
                            iconName: "more_horiz"; iconSize: Style.iconSizeMedium; buttonSize: 32
                            tooltipText: "Sort"
                            onClicked: root.openMenu(plSortMenu, plMoreButton)
                        }
                    }
                }
            }
            Entry {
                visible: !root.wide && Roon.playlistsInRail
                iconName: "queue_music"
                text: "Playlists"
                active: root.currentPage === "playlists"
                onClicked: root.navigateTo("playlists")
            }
            Repeater {
                model: root.wide && Roon.playlistsInRail ? Roon.railPlaylists : null
                delegate: Entry {
                    required property string title
                    required property string oid
                    required smart
                    onClicked: root.openPlaylist(oid)
                    iconName: smart ? "auto_awesome_motion" : "queue_music"
                    text: title
                }
            }
        }
    }
    // Apart from the destinations, as in dux-music: Settings, and Roon's "Exit full screen" (sidebar_exit_fullscreen).
    Column {
        id: bottom
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Style.spacingS
        width: root.width
        spacing: Style.spacingXXS
        topPadding: Style.spacingXS
        Entry { visible: root.fullScreen; iconName: "fullscreen_exit"; text: "Exit full screen"; onClicked: root.exitFullScreen() }
        Entry { id: settings; iconName: "settings"; text: "Settings"; active: root.currentPage === "settings"; onClicked: root.navigateTo("settings") }
    }

    readonly property var playlistSort: Roon.railPlaylistsSort
    // Screenshot hook (Main.playlistHook): "add" or "sort".
    function openPlaylistMenu(which) {
        if (which === "add") plAdd.clicked();
        else plMoreButton.clicked();
    }
    function openMenu(menu, button) {
        // Right edge under the button's right edge; the popup's margins keep it in the window.
        const p = button.mapToItem(root, button.width, button.height + Style.spacingXS);
        menu.x = Math.max(Style.spacingS, p.x - menu.width);
        menu.y = p.y;
        menu.open();
    }
    ActionMenu {
        id: plAddMenu
        // Roon's rail "+": New Playlist, New Smart Playlist.
        items: [{ text: "New Playlist", icon: "playlist_add", action: "playlist" }]
            .concat(Roon.features.smartPlaylists ? [{ text: "New Smart Playlist", icon: "auto_awesome_motion", action: "smart" }] : [])
        onTriggered: action => { if (action === "playlist") root.newPlaylist(); else if (action === "smart") root.newSmartPlaylist(); }
    }
    ActionMenu {
        id: plSortMenu
        readonly property var names: ({ name: "Name", tracks: "Track count", length: "Length", modified: "Date modified" })
        items: [{ text: "Sort by", header: true }].concat(["name", "tracks", "length", "modified"].map(k => ({
            text: names[k], action: k, checked: root.playlistSort.key === k,
            trailingIcon: root.playlistSort.key === k ? (root.playlistSort.ascending ? "arrow_upward" : "arrow_downward") : ""
        })))
        onTriggered: key => Roon.sortPlaylists("rail", key)
    }
}
