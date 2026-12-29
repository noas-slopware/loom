import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// The window's header, after dux-music's: the rail's menu button and the app's name over the rail, Roon's history arrows
// over the page, the search field in the middle of the window, and the top bar's buttons at the end. The compositor draws
// the window's own frame; the header's free room moves the window.
Item {
    id: root
    // The rail's width now and how far it is open (0 to 1), 0 wide on a compact window.
    property real railWidth: 0
    property real railExpansion: 0
    property string appName: "Loom"
    property alias search: search
    property var bookmarks: []
    signal addBookmark
    signal manageBookmarks
    signal openBookmark(int index)
    function showBookmarks() { bookmarkMenu.open(); }
    property bool canBack: false
    property bool canForward: false
    property bool showRefresh: false
    property bool compact: false
    // The Search page puts its own field in the header field's place (searchSlot).
    property bool searchShown: true
    readonly property Item searchSlot: search.room >= 160 && !compact ? slot : null
    signal toggleRail
    signal back
    signal forward
    signal openSettings
    signal refresh
    signal openSearch(string terms)
    signal openItem(var item)
    signal leaveSearch
    // The overflow menu (Roon's ⋯ next to the gear).
    property bool fullScreen: false
    signal toggleFullScreen
    signal showShortcuts
    signal openMini
    signal openAlerts
    function openProfileMenu() { profileMenu.open(); }
    function openMoreMenu() { moreMenu.open(); }
    function openNotifications() { notifications.get().open(); }
    // Roon's share button on album and artist pages (topbar.share): {kind, oid, title} or null.
    property var shareTarget: null
    signal share
    // Year On Record: the gift beside the bell, whatever the sidebar shows; phones find it in the ⋯ menu.
    signal openYearOnRecord
    readonly property bool yearOnRecord: !!Roon.features.yearOnRecord && !!(Roon.libraryStatus && Roon.libraryStatus.yearOnRecord)
    signal openSettingsTab(string tab)
    // Background work (topbar.broo:431-466): a spinner while anything runs, the red alert when something
    // needs attention, the blue "Completed" when finished work waits to be seen.
    readonly property var alertItems: Roon.alerts.items || []
    readonly property bool working: !!Roon.alerts.working || !!Roon.exportRun.running
    readonly property bool completed: alertItems.some(a => a.complete)
    readonly property bool unreadMessages: !!Roon.coreMessages.unread

    height: Math.max(Style.windowChromeHeight, Style.buttonHeightM)

    component HeaderButton: LoomIconButton {
        buttonSize: Style.buttonHeightS
        iconSize: Style.iconSizeMedium
        iconColor: Ui.windowText
    }

    MouseArea {
        anchors.fill: parent
        onPressed: { forceActiveFocus(Qt.MouseFocusReason); if (Window.window) Window.window.startSystemMove(); }
        onDoubleClicked: { const w = Window.window; if (w) w.visibility = w.visibility === Window.Maximized ? Window.Windowed : Window.Maximized; }
    }

    // Over the rail: the menu button on its icons' centre line.
    HeaderButton {
        id: menuButton
        visible: !root.compact
        x: (Style.navigationRailWidth - width) / 2
        anchors.verticalCenter: parent.verticalCenter
        iconName: root.railExpansion >= 0.5 ? "menu_open" : "menu"
        tooltipText: "Navigation (Ctrl+\\)"
        onClicked: root.toggleRail()
    }
    LineText {
        visible: !root.compact && root.railExpansion > 0
        opacity: root.railExpansion
        anchors.left: menuButton.right
        anchors.leftMargin: Style.spacingXS
        anchors.verticalCenter: parent.verticalCenter
        // Uncovered by the rail's edge, like the labels under it.
        width: Math.max(0, root.railWidth - x)
        clip: true
        elide: Text.ElideNone
        text: root.appName
        font.family: Style.displayFontFamily
        font.pixelSize: Style.fontSizeXLarge
        renderType: Text.QtRendering
    }
    Row {
        id: left
        x: root.compact ? Style.spacingM : root.railWidth
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.spacingXS
        HeaderButton {
            iconName: "arrow_back"
            enabled: root.canBack
            tooltipText: "Back (Ctrl+Left)"
            onClicked: root.back()
        }
        HeaderButton {
            visible: !root.compact
            iconName: "arrow_forward"
            enabled: root.canForward
            tooltipText: "Forward (Ctrl+Right)"
            onClicked: root.forward()
        }
        // Roon shows Refresh on streaming service pages only.
        HeaderButton { visible: root.showRefresh; iconName: "refresh"; tooltipText: "Refresh (Ctrl+R)"; onClicked: root.refresh() }
    }

    // In the window's middle, narrower where the buttons beside it need the room.
    SearchPopup {
        id: search
        readonly property real room: 2 * (Math.min(root.width / 2 - left.x - left.width, right.x - root.width / 2) - Style.spacingM)
        visible: !root.compact && root.searchShown && room >= 160
        width: Math.min(420, room)
        x: (root.width - width) / 2
        anchors.verticalCenter: parent.verticalCenter
        onOpenSearch: t => root.openSearch(t)
        onOpenItem: it => root.openItem(it)
        onLeave: root.leaveSearch()
    }
    Item { id: slot; x: search.x; anchors.verticalCenter: parent.verticalCenter; width: search.width; height: search.height }
    Row {
        id: right
        anchors.right: parent.right
        anchors.rightMargin: Style.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.spacingXXS
        HeaderButton {
            visible: !root.compact && root.searchShown && !search.visible
            anchors.verticalCenter: parent.verticalCenter
            iconName: "search"
            tooltipText: "Search (Ctrl+F)"
            onClicked: root.openSearch("")
        }
        // Roon's share button on album and artist pages (opens the share dialog).
        HeaderButton {
            visible: !!root.shareTarget && Roon.shareSupport.linkSharing !== false
            anchors.verticalCenter: parent.verticalCenter
            iconName: "share"
            tooltipText: "Share"
            onClicked: root.share()
        }
        HeaderButton {
            visible: root.yearOnRecord && !root.compact
            anchors.verticalCenter: parent.verticalCenter
            iconName: "featured_seasonal_and_gifts"
            tooltipText: "Your Year On Record"
            onClicked: root.openYearOnRecord()
        }
        // Roon's notifications bell (topbar.notifications): Core messages, a dot while one is unread.
        Item {
            id: bell
            visible: !!Roon.coreMessages.hasMessages
            width: visible ? Style.buttonHeightS : 0
            height: Style.buttonHeightS
            anchors.verticalCenter: parent.verticalCenter
            HeaderButton { anchors.centerIn: parent; iconName: "notifications"; tooltipText: "Notifications"; onClicked: notifications.shown ? notifications.item?.close() : notifications.get().open() }
            Rectangle { visible: root.unreadMessages; x: parent.width - 12; y: 6; width: 8; height: 8; radius: 4; color: Style.error }
            Lazy { id: notifications; NotificationsPopup { anchorItem: bell } }
        }
        // Roon's background work icon (docs: Alerts): the spinner while work runs, the red warning when
        // something needs attention (badge: how many), the blue Completed when finished work waits.
        Item {
            id: alertButton
            visible: ((Roon.alerts.total || 0) > 0 || root.working || root.completed)
            width: visible ? Style.buttonHeightS : 0
            height: Style.buttonHeightS
            anchors.verticalCenter: parent.verticalCenter
            readonly property int attention: Roon.alerts.count || 0
            HeaderButton {
                anchors.centerIn: parent
                iconName: alertButton.attention > 0 ? "warning" : root.working ? "" : root.completed ? "task_alt" : "sync"
                iconFilled: alertButton.attention > 0
                iconColor: alertButton.attention > 0 ? Style.error : root.completed && !root.working ? Style.primary : Style.onSurfaceVariant
                tooltipText: alertButton.attention > 0 ? "Alerts" : root.working ? "Background work" : root.completed ? "Completed" : "Background work"
                onClicked: root.openAlerts()
                DLoadingIndicator {
                    visible: alertButton.attention === 0 && root.working
                    running: visible
                    anchors.centerIn: parent
                    size: 24; 
                }
            }
            Rectangle {
                visible: alertButton.attention > 0
                x: parent.width - width
                y: 0
                width: Math.max(18, badgeText.implicitWidth + 8)
                height: 18
                radius: 9
                color: Style.error
                LineText { id: badgeText; anchors.centerIn: parent; text: alertButton.attention; font.pixelSize: Style.fontSizeSmall - 1; font.weight: Style.fontWeightBold; color: Style.onError }
            }
        }
        // Roon's ⋯: About, Keyboard shortcuts, Enter / Exit full screen.
        HeaderButton {
            id: moreButton
            anchors.verticalCenter: parent.verticalCenter
            iconName: "more_horiz"
            tooltipText: "More"
            onClicked: moreMenu.opened ? moreMenu.close() : moreMenu.open()
            ActionMenu {
                id: moreMenu
                x: moreButton.width - width
                y: moreButton.height + Style.spacingS
                items: (root.yearOnRecord && root.compact ? [{ text: "Your Year On Record", icon: "featured_seasonal_and_gifts", action: "yearOnRecord" }] : []).concat([
                    // Roon's app menu entries (init.broo:338-348).
                    { text: "About", icon: "info", action: "about" },
                    { text: "Keyboard shortcuts", icon: "keyboard", action: "shortcuts" },
                    { text: "Mini player", icon: "pip", action: "mini" },
                    { text: root.fullScreen ? "Exit full screen" : "Enter full screen", icon: root.fullScreen ? "fullscreen_exit" : "fullscreen", action: "fullscreen" }
                ])
                onTriggered: action => {
                    if (action === "yearOnRecord") root.openYearOnRecord();
                    else if (action === "about") root.openSettingsTab("about");
                    else if (action === "shortcuts") root.showShortcuts();
                    else if (action === "mini") root.openMini();
                    else if (action === "fullscreen") root.toggleFullScreen();
                }
            }
        }
        // Roon's bookmarks: Add bookmark…, the saved ones (open that page), Manage bookmarks.
        HeaderButton {
            id: bookmarkButton
            anchors.verticalCenter: parent.verticalCenter
            visible: Roon.features.bookmarks
            iconName: "bookmark"
            tooltipText: "Bookmarks (Ctrl+B)"
            onClicked: bookmarkMenu.opened ? bookmarkMenu.close() : bookmarkMenu.open()
            ActionMenu {
                id: bookmarkMenu
                x: bookmarkButton.width - width
                y: bookmarkButton.height + Style.spacingS
                items: [{ text: "Add bookmark…", icon: "bookmark_add", action: "add" }]
                    .concat(root.bookmarks.length ? [{ separator: true }] : [])
                    .concat(root.bookmarks.map((b, i) => ({ text: b.name, icon: "bookmark", action: "open:" + i })))
                    .concat(root.bookmarks.length ? [{ separator: true }, { text: "Manage bookmarks…", icon: "edit", action: "manage" }] : [])
                onTriggered: action => {
                    if (action === "add") root.addBookmark();
                    else if (action === "manage") root.manageBookmarks();
                    else if (action.startsWith("open:")) root.openBookmark(Number(action.substring(5)));
                }
            }
        }
        // The profile: the profile's picture in an icon button's box, on the row's centre line like the buttons beside it.
        HeaderButton {
            id: avatar
            anchors.verticalCenter: parent.verticalCenter
            readonly property var me: (Roon.profiles || []).find(p => p.id === Roon.profileId) || null
            placeholderIcon: "account_circle"
            imageKey: me ? me.image || "" : ""
            tooltipText: me ? me.name : "Profile"
            onClicked: profileMenu.opened ? profileMenu.close() : profileMenu.open()
            ProfileMenu {
                id: profileMenu
                x: avatar.width - width
                y: avatar.height + Style.spacingS
                onOpenSettings: root.openSettings()
                onManageProfiles: root.openSettingsTab("profiles")
            }
        }
    }
}
