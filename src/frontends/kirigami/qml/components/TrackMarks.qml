import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A track row's title with what Roon draws on it in the Tracks and History tables (LB-58, HM-71): the red tags
// "Unavailable" (not playable), "Corrupt" and "Live", inline icons for LRC lyrics, lyrics and listen later, the
// source ("Local" or "Streaming from TIDAL"), and the heart that toggles favourite (a banned track shows the ban).
// `rowData` is the whole row (loomd's marks: available, corrupt, isLive, hasLrc, hasLyrics, listenLater, service, favorite, banned).
RowLayout {
    id: root
    property string title
    property color titleColor: Kirigami.Theme.textColor
    property var rowData: ({})
    readonly property bool fav: !!rowData.favorite
    readonly property bool banned: !!rowData.banned
    readonly property string source: rowData.service ? "Streaming from " + rowData.service : "Local"

    spacing: Kirigami.Units.smallSpacing

    Controls.Label {
        Layout.fillWidth: true
        Layout.minimumWidth: Kirigami.Units.gridUnit * 3
        text: root.title
        elide: Text.ElideRight
        color: root.titleColor
    }
    Repeater {
        model: [
            { on: root.rowData.available === false, text: "Unavailable" },
            { on: !!root.rowData.corrupt, text: "Corrupt" },
            { on: !!root.rowData.isLive, text: "Live" }
        ]
        delegate: Controls.Label {
            required property var modelData
            visible: modelData.on
            text: modelData.text
            color: Kirigami.Theme.negativeTextColor
            font: Ui.smallFont
        }
    }
    Kirigami.Icon {
        visible: !!root.rowData.hasLrc
        source: "media-playlist-repeat"
        isMask: true
        color: Kirigami.Theme.disabledTextColor
        Layout.preferredWidth: Kirigami.Units.iconSizes.small
        Layout.preferredHeight: Layout.preferredWidth
        HoverHandler { id: lrcHover }
        Controls.ToolTip.visible: ClientOptions.tooltips && lrcHover.hovered
        Controls.ToolTip.text: "Synced lyrics"
    }
    Kirigami.Icon {
        visible: !!root.rowData.hasLyrics
        source: "view-media-lyrics"
        isMask: true
        color: Kirigami.Theme.disabledTextColor
        Layout.preferredWidth: Kirigami.Units.iconSizes.small
        Layout.preferredHeight: Layout.preferredWidth
        HoverHandler { id: lyrHover }
        Controls.ToolTip.visible: ClientOptions.tooltips && lyrHover.hovered
        Controls.ToolTip.text: "Lyrics"
    }
    Kirigami.Icon {
        visible: !!root.rowData.listenLater
        source: "bookmark-new"
        isMask: true
        color: Kirigami.Theme.disabledTextColor
        Layout.preferredWidth: Kirigami.Units.iconSizes.small
        Layout.preferredHeight: Layout.preferredWidth
        HoverHandler { id: llHover }
        Controls.ToolTip.visible: ClientOptions.tooltips && llHover.hovered
        Controls.ToolTip.text: "Listen later"
    }
    Item {
        visible: root.rowData.service !== undefined
        Layout.preferredWidth: Kirigami.Units.iconSizes.small
        Layout.preferredHeight: Layout.preferredWidth
        Kirigami.Icon {
            anchors.fill: parent
            visible: root.rowData.service !== "TIDAL"
            source: root.rowData.service ? "network-server-symbolic" : "drive-harddisk-symbolic"
            isMask: true
            color: Kirigami.Theme.disabledTextColor
        }
        ServiceMark {
            anchors.centerIn: parent
            service: "tidal"
            visible: root.rowData.service === "TIDAL"
            size: parent.width
            color: Kirigami.Theme.disabledTextColor
        }
        HoverHandler { id: srcHover }
        Controls.ToolTip.visible: ClientOptions.tooltips && srcHover.hovered
        Controls.ToolTip.text: root.source
    }
    Controls.ToolButton {
        visible: !!root.rowData.oid
        icon.name: root.banned ? "dialog-cancel" : root.fav ? "emblem-favorite" : "emblem-favorite-symbolic"
        icon.color: root.banned || root.fav ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
        icon.width: Kirigami.Units.iconSizes.small
        icon.height: Kirigami.Units.iconSizes.small
        implicitWidth: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.smallSpacing * 2
        implicitHeight: implicitWidth
        text: root.banned ? "Unban" : root.fav ? "Remove from favorites" : "Add to favorites"
        display: Controls.AbstractButton.IconOnly
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: Roon.trackAction(root.rowData.oid, root.banned ? "unban" : root.fav ? "unfavorite" : "favorite")
    }
}
