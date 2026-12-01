import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Essentials deck (essentials_hero, a bottom sheet on a phone): one card at a time with the cover,
// the track title (to its album), "<album> · <year>", "Shared by: <name>" (Drops info), the listen-later
// toggle, the playing bars and the card menu (Go to album, Contribute Essentials); previous / next and
// close in the header; the clip's volume and mute. The clips play on this device (EssentialsAudio).
// Data: essentialsDeckLoad {focus} -> essentialsDeck; essentialsListenLater {index}.
Popup {
    id: root
    signal openAlbum(string key)
    readonly property var deck: Roon.essentialsDeck || ({})
    readonly property var cards: deck.cards || []
    property int focusIndex: 0
    readonly property var card: cards.length ? cards[Math.max(0, Math.min(focusIndex, cards.length - 1))] : ({})
    readonly property bool sheet: Ui.compact
    property real volume: 0.8
    property bool muted: false
    property bool mutedNoticeClosed: false
    property bool retrying: false
    function openAt(i) { focusIndex = i; Roon.muse("essentialsDeckLoad", { focus: i }); open(); }
    function step(d) {
        const n = Math.max(0, Math.min(cards.length - 1, focusIndex + d));
        if (n === focusIndex) return;
        focusIndex = n;
        retrying = false;
        Roon.muse("essentialsDeckLoad", { focus: n });
    }
    onClosed: { if (audio.item) audio.item.stop(); Roon.muse("essentialsDeckClear"); }
    parent: Overlay.overlay
    modal: true
    focus: true
    width: sheet ? parent.width : Math.min(520, parent.width - Ui.spacingXL * 2)
    height: Math.min(parent.height - (sheet ? Ui.spacingXL : Ui.spacingXL * 2), body.implicitHeight + Ui.spacingXL * 2)
    x: (parent.width - width) / 2
    y: sheet ? parent.height - height : (parent.height - height) / 2
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.5) }
    Shortcut { sequence: "Left"; enabled: root.opened; onActivated: root.step(-1) }
    Shortcut { sequence: "Right"; enabled: root.opened; onActivated: root.step(1) }

    Loader {
        id: audio
        source: "EssentialsAudio.qml"
        onLoaded: { item.volume = Qt.binding(() => root.volume); item.muted = Qt.binding(() => root.muted); item.source = Qt.binding(() => root.opened ? root.card.clipUrl || "" : ""); }
    }
    readonly property bool clipFailed: audio.status === Loader.Error || (!!audio.item && audio.item.failed) || !!card.failure

    contentItem: Column {
        id: body
        spacing: Ui.spacingM
        // The phone sheet's drag handle.
        Rectangle { visible: root.sheet; width: 32; height: 4; radius: 2; color: Theme.onSurfaceVariant; opacity: 0.4; anchors.horizontalCenter: parent.horizontalCenter }
        Row {
            width: parent.width
            StyledText { width: parent.width - 40 * 3; text: "Essentials"; font.pixelSize: Ui.fontSizeXLarge; anchors.verticalCenter: parent.verticalCenter }
            DIconButton { icon: "chevron_left"; tooltip: "Previous"; enabled: root.focusIndex > 0; onClicked: root.step(-1) }
            DIconButton { icon: "chevron_right"; tooltip: "Next"; enabled: root.focusIndex < root.cards.length - 1; onClicked: root.step(1) }
            DIconButton { icon: "close"; tooltip: "Close"; onClicked: root.close() }
        }
        Item {
            width: parent.width
            height: width
            CoverArt { anchors.fill: parent; imageKey: root.card.image || ""; requestSize: 800; radius: Theme.radius("xl"); placeholderIcon: "music_note" }
            // The playing bars (rest bars while paused, a chip while loading).
            Rectangle {
                anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: Ui.spacingM
                width: 40; height: 32; radius: 16
                color: Theme.withAlpha("#000000", 0.55)
                NowPlayingBars { anchors.centerIn: parent; color: "white"; visible: !!audio.item && !audio.item.loading }
                BusyIndicator { anchors.centerIn: parent; width: 24; height: 24; running: !!audio.item && audio.item.loading; visible: running }
            }
            // The device is muted: Roon asks to unmute first.
            Rectangle {
                visible: root.muted && !root.mutedNoticeClosed
                anchors.fill: parent
                radius: Theme.radius("xl")
                color: Theme.withAlpha("#000000", 0.7)
                Column {
                    anchors.centerIn: parent
                    width: parent.width - Ui.spacingXL * 2
                    spacing: Ui.spacingS
                    StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: "Your device is muted"; color: "white"; font.pixelSize: Ui.fontSizeLarge }
                    StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: "Unmute your device to play Essentials"; color: "white" }
                    DButton { anchors.horizontalCenter: parent.horizontalCenter; variant: "tonal"; text: "Close"; onClicked: root.mutedNoticeClosed = true }
                }
            }
            // A clip that failed: "Try again", or "Couldn't play this drop".
            Rectangle {
                visible: root.clipFailed && !(root.muted && !root.mutedNoticeClosed)
                anchors.fill: parent
                radius: Theme.radius("xl")
                color: Theme.withAlpha("#000000", 0.6)
                Column {
                    anchors.centerIn: parent
                    spacing: Ui.spacingS
                    StyledText { anchors.horizontalCenter: parent.horizontalCenter; text: root.retrying ? "Trying again…" : "Couldn't play this drop"; color: "white" }
                    DIconButton {
                        visible: !root.card.failure && !root.retrying
                        anchors.horizontalCenter: parent.horizontalCenter
                        variant: "tonal"; icon: "refresh"; tooltip: "Try again"
                        onClicked: { root.retrying = true; Roon.muse("artistExtrasLoad", { key: root.deck.key || "" }); Roon.muse("essentialsDeckLoad", { focus: root.focusIndex }); }
                    }
                }
            }
        }
        Row {
            width: parent.width
            spacing: Ui.spacingS
            Column {
                width: parent.width - 40 * 2 - Ui.spacingS * 2
                LinkText {
                    width: parent.width
                    text: root.card.trackTitle || ""
                    font.pixelSize: Ui.fontSizeLarge
                    font.weight: Ui.fontWeightMedium
                    linkEnabled: !!root.card.albumKey
                    onActivated: { root.close(); root.openAlbum(root.card.albumKey); }
                }
                StyledText { width: parent.width; visible: text !== ""; text: root.card.subtitle || ""; color: Theme.onSurfaceVariant }
                LinkText { visible: !!root.card.sharedBy; text: root.card.sharedBy || ""; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: dropsInfo.open() }
            }
            DIconButton {
                visible: !!root.deck.listenLaterSupported && !!root.card.listenLaterReady
                icon: "schedule"
                iconFilled: !!root.card.inListenLater
                variant: root.card.inListenLater ? "filled" : "standard"
                tooltip: root.card.inListenLater ? "Remove from listen later" : "Add to listen later"
                onClicked: Roon.muse("essentialsListenLater", { index: root.card.index !== undefined ? root.card.index : root.focusIndex })
            }
            DIconButton {
                id: cardMore
                icon: "more_vert"
                tooltip: "More"
                onClicked: cardMenu.open()
                // menu_essentials_card.
                DMenu {
                    id: cardMenu
                    y: cardMore.height
                    items: (root.card.albumKnown ? [{ text: "Go to album", icon: "album", action: "album" }] : []).concat([{ text: "Contribute Essentials", icon: "add_circle", action: "contribute" }])
                    onTriggered: a => { if (a === "album") { root.close(); root.openAlbum(root.card.albumKey); } else dropsInfo.open(); }
                }
            }
        }
        Row {
            width: parent.width
            spacing: Ui.spacingS
            DIconButton { icon: root.muted ? "volume_off" : "volume_up"; tooltip: root.muted ? "Unmute" : "Mute"; onClicked: { root.muted = !root.muted; root.mutedNoticeClosed = false; } }
            DSlider { width: parent.width - 40 - Ui.spacingS; from: 0; to: 1; value: root.volume; anchors.verticalCenter: parent.verticalCenter; onMoved: v => root.volume = v }
        }
        StyledText { width: parent.width; text: "Drops play on this device, not through your Roon zone."; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap }
    }
    DropsInfoDialog { id: dropsInfo }
}
