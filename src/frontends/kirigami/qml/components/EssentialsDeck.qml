import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Essentials deck (`essentials_hero` on a desktop, `essentials_sheet` on a phone, DT-77 to DT-79): the cards of the artist's
// Essentials one at a time, over the artist page. A card has the cover, the track as a link to its album, "Shared by: <name>"
// (opens the Drops info dialog), the Listen Later toggle, the equalizer mark (bars while it plays, resting bars while paused, a
// chip while it loads) and the card menu (Go to album, Contribute Essentials). The header steps back and forward and closes;
// the volume slider has its mute button; Left / Right step, Escape closes. The clips play on this device, not through the zone.
// loomd serves the cards (essentialsDeckLoad {focus}, essentialsListenLater {index}); the playback stays here.
SheetDialog {
    id: root
    property int index: 0
    property bool muteNotice: true          // the "Your device is muted" overlay, until its Close
    property bool retrying: false
    readonly property var deck: Roon.essentialsDeck || ({})
    readonly property bool fresh: String(deck.key || "") === String(Roon.artist.key || "")
    readonly property var cards: fresh ? (deck.cards || []) : []
    readonly property var card: cards[index] || ({})
    readonly property var pl: playerLoader.item
    readonly property bool canPlay: !!pl
    readonly property bool unplayable: card.failure === "no_track" || card.failure === "lookup_failed" || (!card.clipUrl && !!card.settled)
    readonly property bool cardFailed: !!pl && pl.failed
    readonly property bool deviceMuted: !!pl && pl.muted && (pl.playing || pl.loading)
    readonly property var listenLaterShown: !!deck.listenLaterSupported && !!card.listenLaterReady

    title: "Discover " + (Roon.artist.name || "the Essentials")
    showCloseButton: false
    standardButtons: Kirigami.Dialog.NoButton
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing

    signal infoRequested(string mode)
    function load() { Roon.muse("essentialsDeckLoad", { focus: index }); }
    function openAt(i) {
        index = Math.max(0, i);
        muteNotice = true;
        retrying = false;
        load();
        open();
    }
    function step(d) {
        const n = index + d;
        if (n < 0 || n >= cards.length)
            return;
        index = n;
        muteNotice = true;
        load();
    }
    function startClip() {
        if (!pl)
            return;
        if (card.clipUrl && !unplayable)
            pl.play(card.clipUrl);
        else
            pl.stop();
    }
    function retry() {
        retrying = true;
        startClip();
        retryDone.restart();
    }
    Timer { id: retryDone; interval: 900; onTriggered: root.retrying = false }
    onIndexChanged: startClip()
    onCardChanged: if (opened && !!card.clipUrl && !!pl && String(pl.current) !== String(card.clipUrl)) startClip()
    onOpened: startClip()
    onClosed: {
        if (pl)
            pl.stop();
        Roon.muse("essentialsDeckClear", {});
    }
    // The clip URLs expire: the strip fetched the extras again, so the cards take the new ones.
    Connections {
        target: Roon
        function onArtistExtrasChanged() { if (root.opened) root.load(); }
    }
    Shortcut { sequence: "Left"; enabled: root.opened && !!Roon.artist; onActivated: root.step(-1) }
    Shortcut { sequence: "Right"; enabled: root.opened; onActivated: root.step(1) }

    // Screenshot hooks.
    function shotMenu() { cardMenu.popup(menuButton, 0, menuButton.height); }
    function shotInfo() { infoRequested("shared"); }
    function shotStep(d) { step(Number(d) || 1); }
    function shotListenLater() { llButton.clicked(); }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Loader { id: playerLoader; source: "EssentialsPlayer.qml"; asynchronous: false; Layout.preferredHeight: 0; visible: false }

        // ------------------------------------------------------------ header
        RowLayout {
            Layout.fillWidth: true
            Controls.ToolButton {
                id: prevButton
                icon.name: "go-previous"
                text: "Previous"
                display: Controls.AbstractButton.IconOnly
                enabled: root.index > 0
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.step(-1)
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 3
                horizontalAlignment: Text.AlignHCenter
                text: root.cards.length > 0 ? (root.index + 1) + " / " + root.cards.length : ""
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.ToolButton {
                id: nextButton
                icon.name: "go-next"
                text: "Next"
                display: Controls.AbstractButton.IconOnly
                enabled: root.index + 1 < root.cards.length
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.step(1)
            }
            Controls.ToolButton {
                icon.name: "window-close"
                text: "Close"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.close()
            }
        }

        // ------------------------------------------------------------ the card
        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.gridUnit * (root.sheet ? 14 : 17)
            Layout.preferredHeight: Layout.preferredWidth
            CoverImage {
                anchors.fill: parent
                imageKey: root.card.image || ""
                requestSize: 600
                radius: Kirigami.Units.cornerRadius * 3
                fallbackIcon: "media-optical-audio"
            }
            MouseArea {
                anchors.fill: parent
                enabled: !!root.pl && !root.unplayable && !root.cardFailed
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.pl.playing || root.pl.paused) root.pl.toggle(); else root.startClip()
            }
            // The equalizer mark: bars while it plays, resting bars while paused, a chip while it loads.
            Rectangle {
                id: eq
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: Kirigami.Units.smallSpacing
                height: Kirigami.Units.gridUnit * 1.8
                width: eqRow.implicitWidth + Kirigami.Units.largeSpacing * 1.5
                radius: height / 2
                color: Qt.rgba(0, 0, 0, 0.62)
                visible: !root.unplayable && !root.cardFailed
                Row {
                    id: eqRow
                    anchors.centerIn: parent
                    spacing: Kirigami.Units.smallSpacing
                    Controls.BusyIndicator { visible: !!root.pl && root.pl.loading; running: visible; width: Kirigami.Units.iconSizes.small; height: width }
                    Controls.Label { visible: !!root.pl && root.pl.loading; text: "Loading…"; color: "white"; font: Ui.smallFont }
                    Row {
                        visible: !root.pl || !root.pl.loading
                        spacing: 2
                        height: Kirigami.Units.iconSizes.small
                        Repeater {
                            model: 4
                            delegate: Rectangle {
                                id: eqBar
                                required property int index
                                readonly property bool live: !!root.pl && root.pl.playing
                                width: 3
                                radius: 1
                                color: "white"
                                anchors.bottom: parent.bottom
                                height: Kirigami.Units.iconSizes.small * (live ? 0.9 : 0.3 + 0.08 * (index % 2))
                                SequentialAnimation on height {
                                    running: eqBar.live
                                    loops: Animation.Infinite
                                    NumberAnimation { to: Kirigami.Units.iconSizes.small * (0.35 + 0.15 * eqBar.index); duration: 280 + eqBar.index * 70; easing.type: Easing.InOutSine }
                                    NumberAnimation { to: Kirigami.Units.iconSizes.small * (1.0 - 0.1 * eqBar.index); duration: 260 + eqBar.index * 60; easing.type: Easing.InOutSine }
                                }
                            }
                        }
                    }
                }
            }
            // The device is muted.
            Rectangle {
                anchors.fill: parent
                radius: Kirigami.Units.cornerRadius * 3
                color: Qt.rgba(0, 0, 0, 0.72)
                visible: root.deviceMuted && root.muteNotice
                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 3; color: "white"; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: "Your device is muted" }
                    Controls.Label { Layout.fillWidth: true; color: "white"; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: "Unmute your device to play Essentials" }
                    Controls.Button { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: root.muteNotice = false }
                }
            }
            // The clip failed or the card has no track.
            Rectangle {
                anchors.fill: parent
                radius: Kirigami.Units.cornerRadius * 3
                color: Qt.rgba(0, 0, 0, 0.72)
                visible: root.unplayable || root.cardFailed
                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { Layout.fillWidth: true; color: "white"; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: root.retrying ? "Trying again…" : "Couldn't play this drop" }
                    Controls.RoundButton {
                        Layout.alignment: Qt.AlignHCenter
                        visible: !root.unplayable
                        enabled: !root.retrying
                        icon.name: "view-refresh"
                        text: "Try again"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: root.retry()
                    }
                }
            }
        }

        // ------------------------------------------------------------ what it is
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            LinkText {
                Layout.fillWidth: true
                text: root.card.trackTitle || ""
                horizontalAlignment: Text.AlignHCenter
                font.weight: Font.DemiBold
                href: root.card.albumKey ? Router.href("album", root.card.albumKey) : ""
                onActivated: root.close()
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: !!root.card.subtitle
                horizontalAlignment: Text.AlignHCenter
                text: root.card.subtitle || ""
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
            }
            Controls.ToolButton {
                Layout.alignment: Qt.AlignHCenter
                visible: !!root.card.sharedBy
                text: root.card.sharedBy || ""
                onClicked: root.infoRequested("shared")
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: Kirigami.Units.smallSpacing
            Controls.ToolButton {
                id: llButton
                visible: root.listenLaterShown
                checkable: true
                checked: !!root.card.inListenLater
                icon.name: "chronometer"
                text: "Listen Later"
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: Roon.muse("essentialsListenLater", { index: root.index })
            }
            Controls.ToolButton {
                id: menuButton
                icon.name: "overflow-menu"
                text: "More"
                display: Controls.AbstractButton.IconOnly
                Accessible.role: Accessible.ButtonMenu
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: cardMenu.popup(menuButton, 0, menuButton.height)
                SheetMenu {
                    id: cardMenu
                    Repeater {
                        model: root.card.menu || []
                        delegate: Controls.MenuItem {
                            required property var modelData
                            text: modelData.label || ""
                            icon.name: modelData.id === "goAlbum" ? "media-album-cover" : "list-add"
                            onTriggered: {
                                const o = modelData.open || ({});
                                if (o.page === "album") {
                                    root.close();
                                    Router.go("album", o.key);
                                } else if (o.dialog === "dropsInfo") {
                                    root.infoRequested(o.mode || "contribute");
                                }
                            }
                        }
                    }
                }
            }
        }

        // ------------------------------------------------------------ volume
        RowLayout {
            Layout.fillWidth: true
            visible: !!root.pl
            spacing: Kirigami.Units.smallSpacing
            Controls.ToolButton {
                icon.name: !root.pl || root.pl.mute || root.pl.volume === 0 ? "player-volume-muted" : "player-volume"
                text: !root.pl || root.pl.mute ? "Unmute" : "Mute"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: { if (root.pl.volume === 0) root.pl.volume = 0.7; root.pl.mute = !root.pl.mute; }
            }
            Controls.Slider {
                Layout.fillWidth: true
                from: 0
                to: 1
                value: root.pl ? root.pl.volume : 1
                onMoved: { root.pl.volume = value; if (value > 0) root.pl.mute = false; }
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
            text: "Drops play on this device, not through your Roon zone."
        }
    }
}
