import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "../artist/ArtistRows.js" as Rows

// Roon's Essentials band under the artist's photo (`drops_strip_band`, DT-75): "Discover " + the artist (or "Discover the Essentials"
// when it is narrow), a row of overlapping cover thumbnails (one opens the deck at that card; so does the title), a shimmer
// while the clips load and a retry when they failed. Under it the "For you" call to action "Share your favorite parts →" with
// the line saying how many of the artist's tracks nobody has shared yet; it opens the create dialog. Whether the band shows is the
// setting, `supported`, and clips (or a load in progress). Hide / Show Essentials for this artist is in the artist's ⋯ menu.
ColumnLayout {
    id: root
    readonly property var ess: (Roon.artistExtras && Roon.artistExtras.essentials) || ({})
    readonly property var items: ess.items || []
    readonly property var forYou: ess.forYou || ({})
    readonly property string forYouText: Rows.forYouLine(forYou)
    property bool enabledSetting: true
    readonly property bool hiddenHere: !!(Roon.artistExtras && Roon.artistExtras.essentialsHidden) || !!(Roon.artist && Roon.artist.essentialsHidden)
    readonly property bool narrowBand: width < Kirigami.Units.gridUnit * 22
    readonly property bool shimmer: !!ess.loading && items.length === 0
    visible: enabledSetting && !!ess.supported && !hiddenHere && (items.length > 0 || shimmer || !!ess.failed)
    spacing: Kirigami.Units.smallSpacing

    function openDeck(i) {
        deckLoader.active = true;
        deckLoader.item.openAt(i || 0);
    }
    function openCreate() {
        Roon.muse("dropsCreateLoad", { dark: Kirigami.Theme.backgroundColor.hslLightness < 0.5, compact: root.narrowBand });
        createLoader.active = true;
        createLoader.item.open();
    }
    // Screenshot hooks.
    function shotDeck(i) { openDeck(Number(i) || 0); }
    function shotDeckMenu() { openDeck(0); Qt.callLater(() => deckLoader.item.shotMenu()); }
    function shotDeckInfo() { openDeck(0); Qt.callLater(() => openInfo("shared")); }
    function shotDeckLast() { openDeck(3); }
    function shotCreate() { openCreate(); }
    function shotDeckLater() { openDeck(1); Qt.callLater(() => deckLoader.item.shotListenLater()); }
    function shotDeckStep() { openDeck(0); Qt.callLater(() => deckLoader.item.shotStep(1)); }

    // Clips expire (expiresMs): ask again when they have.
    Timer {
        interval: Math.max(30000, (Number(root.ess.expiresMs) || 0) - 5000)
        running: root.visible && (Number(root.ess.expiresMs) || 0) > 0
        onTriggered: if (Roon.artistExtras && Roon.artistExtras.key) Roon.muse("artistExtrasLoad", { key: Roon.artistExtras.key })
    }
    function openInfo(mode) { infoLoader.active = true; infoLoader.item.mode = mode; infoLoader.item.open(); }
    Loader { id: deckLoader; active: false; sourceComponent: EssentialsDeck { onInfoRequested: mode => root.openInfo(mode) } }
    Loader { id: infoLoader; active: false; sourceComponent: DropsInfoDialog { } }
    Loader {
        id: createLoader
        active: false
        sourceComponent: DropsCreateDialog {
            onInfoRequested: root.openInfo("shared")
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: band.implicitHeight + Kirigami.Units.largeSpacing * 1.5
        radius: Kirigami.Units.cornerRadius * 2
        color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.1)
        border.width: 1
        border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.3)

        RowLayout {
            id: band
            anchors.fill: parent
            anchors.margins: Kirigami.Units.largeSpacing * 0.75
            spacing: Kirigami.Units.largeSpacing

            // The overlapping thumbnails.
            Item {
                readonly property real size: Kirigami.Units.gridUnit * 2.6
                readonly property int count: root.shimmer ? 4 : Math.min(root.items.length, root.narrowBand ? 3 : 6)
                Layout.preferredWidth: count > 0 ? size + (count - 1) * size * 0.62 : 0
                Layout.preferredHeight: size
                Repeater {
                    model: parent.count
                    delegate: Item {
                        id: thumb
                        required property int index
                        readonly property var item: root.items[index] || ({})
                        x: index * parent.size * 0.62
                        width: parent.size
                        height: parent.size
                        scale: thumbHover.hovered ? 1.12 : 1
                        z: thumbHover.hovered ? 10 : parent.count - index
                        Behavior on scale { NumberAnimation { duration: Kirigami.Units.shortDuration } }
                        Rectangle {
                            anchors.fill: parent
                            radius: width * 0.18
                            color: Kirigami.Theme.backgroundColor
                            border.width: 2
                            border.color: Kirigami.Theme.backgroundColor
                            CoverImage {
                                anchors.fill: parent
                                anchors.margins: 2
                                visible: !root.shimmer
                                imageKey: thumb.item.image || ""
                                requestSize: 120
                                radius: parent.radius
                            }
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 2
                                visible: root.shimmer
                                radius: parent.radius
                                color: Kirigami.Theme.disabledTextColor
                                opacity: 0.2
                                SequentialAnimation on opacity {
                                    running: root.shimmer && root.visible
                                    loops: Animation.Infinite
                                    NumberAnimation { to: 0.5; duration: 700; easing.type: Easing.InOutSine }
                                    NumberAnimation { to: 0.15; duration: 700; easing.type: Easing.InOutSine }
                                }
                            }
                        }
                        HoverHandler { id: thumbHover }
                        TapHandler { enabled: !root.shimmer; onTapped: root.openDeck(thumb.index) }
                    }
                }
            }
            Controls.Button {
                Layout.fillWidth: true
                flat: true
                enabled: root.items.length > 0
                contentItem: Controls.Label {
                    text: root.narrowBand ? "Discover the Essentials" : "Discover " + (Roon.artist.name || "the Essentials")
                    elide: Text.ElideRight
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignLeft
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: root.openDeck(0)
            }
            Controls.ToolButton {
                visible: !!root.ess.failed && root.items.length === 0
                icon.name: "view-refresh"
                text: "Try again"
                onClicked: if (Roon.artistExtras && Roon.artistExtras.key) Roon.muse("artistExtrasLoad", { key: Roon.artistExtras.key })
            }
        }
    }

    // The "For you" call to action.
    GridLayout {
        Layout.fillWidth: true
        visible: root.forYouText !== ""
        columns: root.narrowBand ? 1 : 2
        columnSpacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            text: root.forYouText
            color: Kirigami.Theme.disabledTextColor
            wrapMode: Text.Wrap
            font: Ui.smallFont
        }
        Controls.Button {
            id: forYouButton
            flat: true
            text: "Share your favorite parts →"
            onClicked: root.openCreate()
        }
    }
}
