import QtQuick
import QtQuick.Controls.Basic
import Loom

// Top of the content pane: back/forward (Roon's history arrows) on the left,
// bookmarks and the profile on the right. Search lives on the rail's FAB.
Item {
    id: root
    property var bookmarks: []
    signal addBookmark
    signal manageBookmarks
    signal openBookmark(int index)
    function showBookmarks() { bookmarkMenu.open(); }
    property bool canBack: false
    property bool canForward: false
    property bool showRefresh: false
    // Now Playing (Roon's Ctrl+S overlay): ✕ closes it, and the page puts its own switcher
    // where bookmarks and the profile sit.
    property bool closeMode: false
    // Compact windows: the navigation drawer's button leads the bar.
    property bool compact: false
    // The sidebar's bottom bar (Forward, background work, notifications, bookmarks, settings, profile, more) is on
    // screen. Roon draws those only there, and in the top bar only while the bar isn't showing (a collapsed
    // sidebar, a phone), never both (topbar.broo:574-685 / home.broo:4842-4930).
    property bool bottomBarShown: false
    signal openDrawer
    signal back
    signal close
    signal forward
    signal openSettings
    signal refresh
    // The overflow menu (Roon's ⋯ next to the gear).
    property bool fullScreen: false
    signal toggleFullScreen
    signal showShortcuts
    signal openAlerts
    // The sidebar bottom bar opens these menus from its own buttons, upward.
    function showMenuAt(which, item) {
        const m = which === "bookmarks" ? bookmarkMenu : which === "more" ? moreMenu : profileMenu;
        m.parent = item;
        const h = m.height > 0 ? m.height : m.implicitHeight;
        m.x = which === "profile" ? 0 : -(m.width > 0 ? m.width : m.implicitWidth) / 2;
        m.y = -h - Ui.spacingS;
        m.open();
    }
    function openProfileMenu() { profileMenu.open(); }
    function openMoreMenu() { moreMenu.open(); }
    function openNotifications() { notifications.open(); }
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

    height: 64

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Ui.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Ui.spacingS
        // The drawer's button; a dot while Roon's hamburger has one (alerts, work, unread messages).
        Item {
            visible: root.compact && !root.closeMode
            width: visible ? 40 : 0; height: 40
            anchors.verticalCenter: parent.verticalCenter
            DIconButton { anchors.centerIn: parent; icon: "menu"; tooltip: "Navigation"; onClicked: root.openDrawer() }
            Rectangle {
                visible: (Roon.alerts.count || 0) > 0 || root.working || root.unreadMessages
                x: parent.width - 12; y: 6
                width: 8; height: 8; radius: 4
                color: Theme.error
            }
        }
        DIconButton {
            icon: root.closeMode ? "close" : "arrow_back"
            variant: "tonal"
            enabled: root.closeMode || root.canBack
            tooltip: root.closeMode ? "Close\tCtrl+S" : "Back\tCtrl+Left"
            onClicked: root.closeMode ? root.close() : root.back()
        }
        DIconButton {
            visible: !root.closeMode && !root.compact && !root.bottomBarShown
            icon: "arrow_forward"
            variant: "tonal"
            enabled: root.canForward
            tooltip: "Forward\tCtrl+Right"
            onClicked: root.forward()
        }
        // Roon shows Refresh on streaming service pages only.
        DIconButton { visible: root.showRefresh && !root.closeMode; icon: "refresh"; variant: "tonal"; tooltip: "Refresh\tCtrl+R"; onClicked: root.refresh() }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: Ui.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Ui.spacingXS
        visible: !root.closeMode
        // Roon's share button on album and artist pages (opens the share dialog).
        DIconButton {
            visible: !!root.shareTarget && Roon.shareSupport.linkSharing !== false
            anchors.verticalCenter: parent.verticalCenter
            icon: "share"
            tooltip: "Share"
            onClicked: root.share()
        }
        DIconButton {
            visible: root.yearOnRecord && !root.compact
            anchors.verticalCenter: parent.verticalCenter
            icon: "featured_seasonal_and_gifts"
            tooltip: "Your Year On Record"
            onClicked: root.openYearOnRecord()
        }
        // Roon's notifications bell (topbar.notifications): Core messages, a dot while one is unread.
        Item {
            id: bell
            visible: !!Roon.coreMessages.hasMessages && !root.bottomBarShown
            width: visible ? Ui.buttonHeightS : 0
            height: Ui.buttonHeightS
            anchors.verticalCenter: parent.verticalCenter
            DIconButton { anchors.centerIn: parent; icon: "notifications"; tooltip: "Notifications"; onClicked: notifications.opened ? notifications.close() : notifications.open() }
            Rectangle { visible: root.unreadMessages; x: parent.width - 12; y: 6; width: 8; height: 8; radius: 4; color: Theme.error }
            NotificationsPopup { id: notifications; anchorItem: bell }
        }
        // Roon's background work icon (docs: Alerts): the spinner while work runs, the red warning when
        // something needs attention (badge: how many), the blue Completed when finished work waits.
        Item {
            id: alertButton
            visible: ((Roon.alerts.total || 0) > 0 || root.working || root.completed) && !root.bottomBarShown
            width: visible ? Ui.buttonHeightS : 0
            height: Ui.buttonHeightS
            anchors.verticalCenter: parent.verticalCenter
            readonly property int attention: Roon.alerts.count || 0
            DIconButton {
                anchors.centerIn: parent
                icon: alertButton.attention > 0 ? "warning" : root.working ? "" : root.completed ? "task_alt" : "sync"
                iconFilled: alertButton.attention > 0
                iconColor: alertButton.attention > 0 ? Theme.error : root.completed && !root.working ? Theme.primary : Theme.onSurfaceVariant
                tooltip: alertButton.attention > 0 ? "Alerts" : root.working ? "Background work" : root.completed ? "Completed" : "Background work"
                onClicked: root.openAlerts()
                BusyIndicator {
                    visible: alertButton.attention === 0 && root.working
                    running: visible
                    anchors.centerIn: parent
                    width: 24; height: 24
                }
            }
            Rectangle {
                visible: alertButton.attention > 0
                x: parent.width - width
                y: 0
                width: Math.max(18, badgeText.implicitWidth + 8)
                height: 18
                radius: 9
                color: Theme.error
                StyledText { id: badgeText; anchors.centerIn: parent; text: alertButton.attention; font.pixelSize: Ui.fontSizeSmall - 1; font.weight: Ui.fontWeightBold; color: Theme.onError }
            }
        }
        // Roon's ⋯: About, Keyboard shortcuts, Enter / Exit full screen.
        DIconButton {
            id: moreButton
            anchors.verticalCenter: parent.verticalCenter
            visible: !root.bottomBarShown
            icon: "more_horiz"
            tooltip: "More"
            onClicked: moreMenu.opened ? moreMenu.close() : moreMenu.open()
            DMenu {
                id: moreMenu
                x: moreButton.width - width
                y: moreButton.height + Ui.spacingS
                items: (root.yearOnRecord && root.compact ? [{ text: "Your Year On Record", icon: "featured_seasonal_and_gifts", action: "yearOnRecord" }] : []).concat([
                    // Roon's app menu entries (init.broo:338-348).
                    { text: "About", icon: "info", action: "about" },
                    { text: "Keyboard shortcuts", icon: "keyboard", action: "shortcuts" },
                    { text: root.fullScreen ? "Exit full screen" : "Enter full screen", icon: root.fullScreen ? "fullscreen_exit" : "fullscreen", action: "fullscreen" }
                ])
                onTriggered: action => {
                    if (action === "yearOnRecord") root.openYearOnRecord();
                    else if (action === "about") root.openSettingsTab("about");
                    else if (action === "shortcuts") root.showShortcuts();
                    else if (action === "fullscreen") root.toggleFullScreen();
                }
            }
        }
        // Roon's bookmarks: Add bookmark…, the saved ones (open that page), Manage bookmarks.
        DIconButton {
            id: bookmarkButton
            anchors.verticalCenter: parent.verticalCenter
            visible: !root.bottomBarShown && Roon.features.bookmarks
            icon: "bookmark"
            tooltip: "Bookmarks\tCtrl+B"
            onClicked: bookmarkMenu.opened ? bookmarkMenu.close() : bookmarkMenu.open()
            DMenu {
                id: bookmarkMenu
                x: bookmarkButton.width - width
                y: bookmarkButton.height + Ui.spacingS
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
        DIconButton {
            id: avatar
            visible: !root.bottomBarShown
            anchors.verticalCenter: parent.verticalCenter
            readonly property var me: (Roon.profiles || []).find(p => p.id === Roon.profileId) || null
            icon: "account_circle"
            imageKey: me ? me.image || "" : ""
            tooltip: me ? me.name : "Profile"
            onClicked: profileMenu.opened ? profileMenu.close() : profileMenu.open()
            ProfileMenu {
                id: profileMenu
                x: avatar.width - width
                y: avatar.height + Ui.spacingS
                onOpenSettings: root.openSettings()
                onManageProfiles: root.openSettingsTab("profiles")
            }
        }
    }
}
