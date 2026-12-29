import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Essentials deck (essentials_hero, a bottom sheet on a phone): one card at a time with the cover,
// the track title (to its album), "<album> · <year>", "Shared by: <name>" (Drops info), the listen-later
// toggle, the playing bars and the card menu (Go to album); previous / next and
// close in the header; the clip's volume and mute. The clips play on this device (EssentialsAudio).
// Data: essentialsDeckLoad {focus} -> essentialsDeck; essentialsListenLater {index}.
LoomPopup {
    id: root
    dialog: !Ui.compact
    placesItself: true
    signal openAlbum(string key)
    readonly property var deck: Roon.essentialsDeck || ({})
    readonly property var cards: deck.cards || []
    property int focusIndex: 0
    readonly property var card: cards.length ? cards[Math.max(0, Math.min(focusIndex, cards.length - 1))] : ({})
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
    width: sheet ? parent.width : Math.min(520, parent.width - Style.spacingXL * 2)
    height: Math.min(parent.height - (sheet ? Style.spacingXL : Style.spacingXL * 2), body.implicitHeight + Style.spacingXL * 2)
    x: Math.round((parent.width - width) / 2)
    y: sheet ? parent.height - height : Math.round((parent.height - height) / 2)
    padding: Style.spacingXL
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
        spacing: Style.spacingM
        // The phone sheet's drag handle.
        Rectangle { visible: root.sheet; width: 32; height: 4; radius: 2; color: Style.onSurfaceVariant; opacity: 0.4; anchors.horizontalCenter: parent.horizontalCenter }
        Row {
            width: parent.width
            LineText { width: parent.width - 40 * 3; text: "Essentials"; font.pixelSize: Style.fontSizeXLarge; anchors.verticalCenter: parent.verticalCenter }
            LoomIconButton { iconName: "chevron_left"; tooltipText: "Previous"; enabled: root.focusIndex > 0; onClicked: root.step(-1) }
            LoomIconButton { iconName: "chevron_right"; tooltipText: "Next"; enabled: root.focusIndex < root.cards.length - 1; onClicked: root.step(1) }
            LoomIconButton { iconName: "close"; tooltipText: "Close"; onClicked: root.close() }
        }
        Item {
            width: parent.width
            height: width
            CoverArt { anchors.fill: parent; imageKey: root.card.image || ""; requestSize: 800; radius: Style.cornerRadiusXL; placeholderIcon: "music_note" }
            // The playing bars (rest bars while paused, a chip while loading).
            Rectangle {
                anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: Style.spacingM
                width: 40; height: 32; radius: 16
                color: Style.withAlpha("#000000", 0.55)
                NowPlayingBars { anchors.centerIn: parent; color: "white"; visible: !!audio.item && !audio.item.loading }
                DLoadingIndicator { anchors.centerIn: parent; size: 24; running: !!audio.item && audio.item.loading; visible: running }
            }
            // The device is muted: Roon asks to unmute first.
            Rectangle {
                visible: root.muted && !root.mutedNoticeClosed
                anchors.fill: parent
                radius: Style.cornerRadiusXL
                color: Style.withAlpha("#000000", 0.7)
                Column {
                    anchors.centerIn: parent
                    width: parent.width - Style.spacingXL * 2
                    spacing: Style.spacingS
                    LineText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: "Your device is muted"; color: "white"; font.pixelSize: Style.fontSizeLarge }
                    LineText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: "Unmute your device to play Essentials"; color: "white" }
                    LoomButton { anchors.horizontalCenter: parent.horizontalCenter; variant: "tonal"; text: "Close"; onClicked: root.mutedNoticeClosed = true }
                }
            }
            // A clip that failed: "Try again", or "Couldn't play this drop".
            Rectangle {
                visible: root.clipFailed && !(root.muted && !root.mutedNoticeClosed)
                anchors.fill: parent
                radius: Style.cornerRadiusXL
                color: Style.withAlpha("#000000", 0.6)
                Column {
                    anchors.centerIn: parent
                    spacing: Style.spacingS
                    LineText { anchors.horizontalCenter: parent.horizontalCenter; text: root.retrying ? "Trying again…" : "Couldn't play this drop"; color: "white" }
                    LoomIconButton {
                        visible: !root.card.failure && !root.retrying
                        anchors.horizontalCenter: parent.horizontalCenter
                        variant: "tonal"; iconName: "refresh"; tooltipText: "Try again"
                        onClicked: { root.retrying = true; Roon.muse("artistExtrasLoad", { key: root.deck.key || "" }); Roon.muse("essentialsDeckLoad", { focus: root.focusIndex }); }
                    }
                }
            }
        }
        Row {
            width: parent.width
            spacing: Style.spacingS
            Column {
                width: parent.width - 40 * 2 - Style.spacingS * 2
                LinkText {
                    width: parent.width
                    text: root.card.trackTitle || ""
                    font.pixelSize: Style.fontSizeLarge
                    font.weight: Style.fontWeightMedium
                    linkEnabled: !!root.card.albumKey
                    onActivated: { root.close(); root.openAlbum(root.card.albumKey); }
                }
                LineText { width: parent.width; visible: text !== ""; text: root.card.subtitle || ""; color: Style.onSurfaceVariant }
                LinkText { visible: !!root.card.sharedBy; text: root.card.sharedBy || ""; color: Style.primary; font.pixelSize: Style.fontSizeSmall; onActivated: dropsInfo.get().open() }
            }
            LoomIconButton {
                visible: !!root.deck.listenLaterSupported && !!root.card.listenLaterReady
                iconName: "schedule"
                iconFilled: !!root.card.inListenLater
                variant: root.card.inListenLater ? "filled" : "standard"
                tooltipText: root.card.inListenLater ? "Remove from listen later" : "Add to listen later"
                onClicked: Roon.muse("essentialsListenLater", { index: root.card.index !== undefined ? root.card.index : root.focusIndex })
            }
            LoomIconButton {
                id: cardMore
                iconName: "more_vert"
                tooltipText: "More"
                onClicked: cardMenu.open()
                // menu_essentials_card.
                ActionMenu {
                    id: cardMenu
                    y: cardMore.height
                    items: root.card.albumKnown ? [{ text: "Go to album", icon: "album", action: "album" }] : []
                    onTriggered: a => { if (a === "album") { root.close(); root.openAlbum(root.card.albumKey); } }
                }
            }
        }
        Row {
            width: parent.width
            spacing: Style.spacingS
            LoomIconButton { iconName: root.muted ? "volume_off" : "volume_up"; tooltipText: root.muted ? "Unmute" : "Mute"; onClicked: { root.muted = !root.muted; root.mutedNoticeClosed = false; } }
            LoomSlider { width: parent.width - 40 - Style.spacingS; from: 0; to: 1; value: root.volume; anchors.verticalCenter: parent.verticalCenter; onMoved: v => root.volume = v }
        }
        LineText { width: parent.width; text: "Drops play on this device, not through your Roon zone."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap }
    }
    Lazy { id: dropsInfo; DropsInfoDialog {} }
}
