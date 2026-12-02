import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One track of the artist page's Tracks list and of its view-all pages: play marker, cover, title, "on <album>", length, ⋯.
// A click plays it; while selecting a click ticks it. Right click and long press open the track's menu.
Controls.ItemDelegate {
    id: row
    property var track: ({})
    property bool selectMode: false
    property bool picked: false
    signal ticked
    readonly property bool playing: !!track.trackKey && track.trackKey === Roon.nowPlayingInfo.trackKey

    highlighted: picked
    onPressed: hold.consumed = false
    onClicked: {
        if (hold.consumed)
            return;
        if (selectMode)
            row.ticked();
        else
            Roon.trackAction(track.oid, "now");
    }
    ContextTrigger {
        id: hold
        menuKind: "track"
        menuOid: row.track.oid || ""
        menuContext: "search"
        menuHint: ({ title: row.track.title || "", subtitle: row.track.subtitle || "", image: row.track.image || "" })
    }
    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing
        Item {
            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
            NowPlayingBars { anchors.centerIn: parent; visible: row.playing && !row.selectMode }
            Kirigami.Icon {
                anchors.fill: parent
                visible: !row.playing || row.selectMode
                source: row.selectMode ? (row.picked ? "checkbox" : "checkbox-unchecked-symbolic") : "media-playback-start"
                color: Kirigami.Theme.highlightColor
                isMask: !row.selectMode
            }
        }
        CoverImage {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
            Layout.preferredHeight: Kirigami.Units.gridUnit * 2.6
            imageKey: row.track.image || ""
            requestSize: 120
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                text: row.track.title || ""
                elide: Text.ElideRight
                color: row.playing ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
            }
            LinkLine {
                Layout.fillWidth: true
                label: "on"
                kind: "album"
                links: row.track.albumKey ? [{ key: row.track.albumKey, name: row.track.albumTitle || row.track.detail || "" }] : []
                font: Ui.smallFont
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                maximumLineCount: 1
            }
        }
        Controls.Label {
            text: Ui.formatTime(row.track.length)
            color: Kirigami.Theme.disabledTextColor
            font.features: { "tnum": 1 }
        }
        Controls.ToolButton {
            icon.name: "overflow-menu"
            text: "More"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: Router.window.openContextMenu("track", row.track.oid, {
                context: "search", title: row.track.title || "", subtitle: row.track.subtitle || "", image: row.track.image || "" })
        }
    }
}
