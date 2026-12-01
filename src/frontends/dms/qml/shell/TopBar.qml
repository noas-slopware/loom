import QtQuick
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
    function openProfileMenu() { profileMenu.open(); }
    function openMoreMenu() { moreMenu.open(); }

    height: 64

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Ui.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Ui.spacingS
        DIconButton { visible: root.compact && !root.closeMode; icon: "menu"; tooltip: "Navigation"; onClicked: root.openDrawer() }
        DIconButton {
            icon: root.closeMode ? "close" : "arrow_back"
            variant: "tonal"
            enabled: root.closeMode || root.canBack
            tooltip: root.closeMode ? "Close (Ctrl+S)" : "Back (Ctrl+Left)"
            onClicked: root.closeMode ? root.close() : root.back()
        }
        // Roon shows Refresh on streaming service pages only; forward stays on Ctrl+Right.
        DIconButton { visible: root.showRefresh && !root.closeMode; icon: "refresh"; variant: "tonal"; tooltip: "Refresh"; onClicked: root.refresh() }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: Ui.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Ui.spacingXS
        visible: !root.closeMode
        // Roon's warning triangle (docs: Alerts): shown while the Core has anything to say; the badge counts what needs attention.
        Item {
            id: alertButton
            visible: (Roon.alerts.total || 0) > 0
            width: visible ? 48 : 0
            height: 48
            anchors.verticalCenter: parent.verticalCenter
            readonly property int attention: Roon.alerts.count || 0
            DIconButton {
                anchors.centerIn: parent
                icon: alertButton.attention > 0 ? "warning" : "notifications"
                iconFilled: alertButton.attention > 0
                iconColor: alertButton.attention > 0 ? Theme.error : Theme.onSurfaceVariant
                tooltip: alertButton.attention > 0 ? "Alerts (" + alertButton.attention + ")" : "Alerts"
                onClicked: root.openAlerts()
            }
            Rectangle {
                visible: alertButton.attention > 0
                x: parent.width - width - 4
                y: 4
                width: Math.max(18, badgeText.implicitWidth + 8)
                height: 18
                radius: 9
                color: Theme.error
                StyledText { id: badgeText; anchors.centerIn: parent; text: alertButton.attention; font.pixelSize: Ui.fontSizeSmall - 1; font.weight: Ui.fontWeightBold; color: Theme.onError }
            }
        }
        // Roon's ⋯: Community, Support, Roon Store, Enter / Exit full screen (plus the shortcuts list).
        DIconButton {
            id: moreButton
            icon: "more_horiz"
            tooltip: "More"
            onClicked: moreMenu.opened ? moreMenu.close() : moreMenu.open()
            DMenu {
                id: moreMenu
                x: moreButton.width - width
                y: moreButton.height + Ui.spacingS
                items: [
                    { text: "Community", icon: "forum", action: "community" },
                    { text: "Support", icon: "support", action: "support" },
                    { text: "Roon Store", icon: "storefront", action: "store" },
                    { separator: true },
                    { text: "Keyboard shortcuts", icon: "keyboard", action: "shortcuts" },
                    { text: root.fullScreen ? "Exit full screen" : "Enter full screen", icon: root.fullScreen ? "fullscreen_exit" : "fullscreen", action: "fullscreen" }
                ]
                onTriggered: action => {
                    if (action === "community") Qt.openUrlExternally("https://go.roonlabs.com/Roon/community");
                    else if (action === "support") Qt.openUrlExternally("https://go.roonlabs.com/Roon/HelpCenter");
                    else if (action === "store") Qt.openUrlExternally("https://go.roonlabs.com/Roon/sidebar-roonstore");
                    else if (action === "shortcuts") root.showShortcuts();
                    else if (action === "fullscreen") root.toggleFullScreen();
                }
            }
        }
        // Roon's bookmarks: Add bookmark…, the saved ones (open that page), Manage bookmarks.
        DIconButton {
            id: bookmarkButton
            icon: "bookmark"
            tooltip: "Bookmarks (Ctrl+B)"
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
        Item {
            id: avatar
            width: 40
            height: 40
            anchors.verticalCenter: parent.verticalCenter
            readonly property var me: (Roon.profiles || []).find(p => p.id === Roon.profileId) || null
            CoverArt {
                anchors.fill: parent
                circle: true
                requestSize: 80
                imageKey: avatar.me ? avatar.me.image || "" : ""
                placeholderIcon: "person"
            }
            StateLayer { radius: width / 2; hovered: avatarArea.containsMouse; pressed: avatarArea.pressed }
            Loader {
                active: avatarArea.containsMouse && !avatarArea.pressed
                sourceComponent: Item { DTooltip { target: avatar; text: avatar.me ? avatar.me.name : "Profile" } }
            }
            MouseArea {
                id: avatarArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: profileMenu.opened ? profileMenu.close() : profileMenu.open()
            }
            Accessible.role: Accessible.Button
            Accessible.name: avatar.me ? avatar.me.name : "Profile"
            ProfileMenu {
                id: profileMenu
                x: avatar.width - width
                y: avatar.height + Ui.spacingS
                onOpenSettings: root.openSettings()
            }
        }
    }
}
