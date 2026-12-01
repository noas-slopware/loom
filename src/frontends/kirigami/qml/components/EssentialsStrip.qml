import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Discover the Essentials": the strip of clips on an artist page (artistExtras.essentials). A card
// plays its 30 second clip here, on this machine's own audio output, through Qt Multimedia; when that
// is not installed the card opens the item instead (its album). Hide / Show Essentials for this artist
// is essentialsHide. Whether the strip shows is the setting, `supported` and a non-empty list.
ColumnLayout {
    id: root
    readonly property var ess: (Roon.artistExtras && Roon.artistExtras.essentials) || ({})
    readonly property var items: ess.items || []
    readonly property bool canPlay: player.status === Loader.Ready
    property bool enabledSetting: true
    // Hidden for this artist (artist.essentialsHidden / artistExtras.essentialsHidden): the strip collapses to one line
    // that brings it back, so "Show Essentials for this artist" is still reachable.
    readonly property bool hiddenHere: !!(Roon.artistExtras && Roon.artistExtras.essentialsHidden) || !!(Roon.artist && Roon.artist.essentialsHidden)
    visible: enabledSetting && !!ess.supported && (items.length > 0 || hiddenHere)
    spacing: Kirigami.Units.smallSpacing

    // Clips expire (expiresMs): ask again when they have.
    Timer {
        interval: Math.max(30000, (Number(root.ess.expiresMs) || 0) - 5000)
        running: root.visible && (Number(root.ess.expiresMs) || 0) > 0
        onTriggered: if (Roon.artistExtras && Roon.artistExtras.key) Roon.muse("artistExtrasLoad", { key: Roon.artistExtras.key })
    }

    Loader { id: player; source: "EssentialsPlayer.qml"; active: root.visible; asynchronous: false }
    readonly property var pl: player.item
    Component.onDestruction: if (pl) pl.stop()

    RowLayout {
        Layout.fillWidth: true
        Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Essentials to explore"; elide: Text.ElideRight }
        Controls.Button {
            visible: root.hiddenHere
            text: "Show Essentials for this artist"
            icon.name: "view-visible"
            onClicked: Roon.muse("essentialsHide", { hidden: false })
        }
        Controls.ToolButton {
            id: essMore
            visible: !root.hiddenHere
            icon.name: "overflow-menu"
            text: "More"
            display: Controls.AbstractButton.IconOnly
            onClicked: essMenu.popup(essMore, essMore.width - essMenu.implicitWidth, essMore.height)
            Controls.Menu {
                id: essMenu
                Controls.MenuItem { text: "Hide Essentials for this artist"; icon.name: "view-hidden"; onTriggered: Roon.muse("essentialsHide", { hidden: true }) }
            }
        }
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: !!root.pl && root.pl.muted
        text: "Unmute your device to play Essentials"
        color: Kirigami.Theme.neutralTextColor
        font: Ui.smallFont
    }
    ListView {
        id: list
        visible: !root.hiddenHere
        Layout.fillWidth: true
        Layout.preferredHeight: Kirigami.Units.gridUnit * 11.5
        orientation: ListView.Horizontal
        spacing: Kirigami.Units.largeSpacing
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.items
        delegate: Controls.ItemDelegate {
            id: card
            required property var modelData
            readonly property bool playingThis: !!root.pl && root.pl.playing && String(root.pl.current) === String(modelData.clipUrl)
            width: Kirigami.Units.gridUnit * 9
            height: ListView.view.height
            padding: 0
            onClicked: {
                if (root.canPlay && root.pl && modelData.clipUrl)
                    root.pl.toggle(modelData.clipUrl);
                else if (modelData.album)
                    Router.go("album", modelData.album);
            }
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                CoverImage {
                    Layout.fillWidth: true
                    Layout.preferredHeight: width
                    imageKey: card.modelData.image || ""
                    requestSize: 300
                    radius: Kirigami.Units.cornerRadius * 2
                    Rectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: Kirigami.Units.smallSpacing
                        width: Kirigami.Units.gridUnit * 2
                        height: width
                        radius: width / 2
                        color: Qt.rgba(0, 0, 0, 0.62)
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Kirigami.Units.iconSizes.smallMedium
                            height: width
                            source: card.playingThis ? "media-playback-stop" : (root.canPlay ? "media-playback-start" : "go-next")
                            color: "white"
                            isMask: true
                        }
                    }
                }
                Controls.Label { Layout.fillWidth: true; text: card.modelData.track || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                Controls.Label {
                    Layout.fillWidth: true
                    text: [card.modelData.album, card.modelData.year].filter(x => !!x).join(" · ")
                    elide: Text.ElideRight
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: !!card.modelData.sharer
                    spacing: Kirigami.Units.smallSpacing
                    PersonAvatar {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        name: card.modelData.sharer ? card.modelData.sharer.name : ""
                        imageKey: card.modelData.sharer ? card.modelData.sharer.avatar || "" : ""
                        requestSize: 48
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: card.modelData.sharer ? card.modelData.sharer.name : ""
                        elide: Text.ElideRight
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                Item { Layout.fillHeight: true }
            }
        }
    }
}
