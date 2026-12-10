import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Daily Mix page (DT-124 to DT-128), opened from Home's mix cards: the cover (the performer's photo or the
// genre's images), small caps "Daily Mix", the name ("<performer> Mix" / "<genre> Mix"), the touchstones, "N tracks | length",
// the play buttons and Save (as a playlist), then the tracks: Title, Artist, Album, Length. A tap plays from that track.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})

    readonly property string oid: navArgs && navArgs.oid ? String(navArgs.oid) : ""
    readonly property bool current: !!Roon.mix && Roon.mix.oid === oid && oid !== ""
    // While the global holds another mix (Back to this page from another one), the page keeps what it showed: emptied,
    // it was built again from nothing when its own mix came back, a full refresh of the page on every Back.
    property var kept: ({})
    readonly property var mix: current ? Roon.mix : kept
    onMixChanged: if (current) kept = mix
    readonly property var items: Roon.list("mixItems")
    property int revision: 0
    readonly property var rows: {
        page.revision;
        const out = [];
        for (let i = 0; i < items.count; i++)
            out.push(items.get(i));
        return out;
    }
    readonly property bool failed: current && !mix.loading && (mix.status === "NotFound" || !!mix.error)
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 36
    readonly property var images: (mix.images || []).slice(0, 4)

    title: mix.title || "Daily Mix"
    titleDelegate: Component { PinnedTitle { flickable: page.flickable; title: page.mix.title || ""; kicker: "Daily Mix" } }

    function reload() { if (oid !== "") Roon.muse("openMix", { oid: oid }); }
    Component.onCompleted: reload()
    onOidChanged: reload()
    Connections {
        target: page.items
        function onCountChanged() { page.revision++; }
        function onDataChanged() { page.revision++; }
    }

    // Roon's "mix_details_format_length".
    function lengthWords(seconds) {
        const s = Math.round(seconds || 0);
        if (s <= 0)
            return "";
        if (s < 60)
            return Ui.plural(s, "second");
        if (s < 3600)
            return Ui.plural(Math.ceil(s / 60), "minute");
        return Ui.plural(Math.ceil(s / 3600), "hour");
    }
    function play(how) { Roon.playHome("mix", oid, how); }
    // Tap: play from this track on (the Core's PlayMix only starts at the top, so the rest of the mix follows as tracks).
    function playFrom(index) {
        const oids = rows.slice(index).map(r => r.oid).filter(o => !!o);
        if (oids.length > 0)
            Roon.muse("playSelection", { kind: "track", oids: oids, how: "now" });
    }
    function shotSave() { saveDialog.openFor(oid, mix.saveName || ""); }

    SaveMixDialog { id: saveDialog }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Kirigami.Units.gridUnit * 2
            visible: !page.current || !!page.mix.loading && !page.mix.title
            running: visible
        }
        EmptyState {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 2
            visible: page.failed
            iconName: "dialog-warning"
            text: page.mix.error || "There was an error loading your mix."
        }

        GridLayout {
            Layout.fillWidth: true
            visible: page.current && !page.failed && !!page.mix.title
            columns: page.narrow ? 1 : 2
            columnSpacing: Kirigami.Units.gridUnit * 1.5
            rowSpacing: Kirigami.Units.largeSpacing

            Item {
                id: coverBox
                Layout.alignment: page.narrow ? Qt.AlignHCenter : Qt.AlignTop
                Layout.preferredWidth: Kirigami.Units.gridUnit * (page.narrow ? 9 : 11)
                Layout.preferredHeight: Layout.preferredWidth
                CoverImage {
                    anchors.fill: parent
                    visible: page.images.length < 2
                    imageKey: page.mix.image || ""
                    requestSize: 400
                    round: page.mix.kind === "performer"
                    radius: Kirigami.Units.cornerRadius * 2
                    fallbackIcon: "media-playlist-audio"
                }
                GridLayout {
                    anchors.fill: parent
                    visible: page.images.length >= 2
                    columns: 2
                    rowSpacing: Kirigami.Units.smallSpacing / 2
                    columnSpacing: Kirigami.Units.smallSpacing / 2
                    Repeater {
                        model: page.images.length >= 2 ? page.images : []
                        delegate: CoverImage {
                            required property string modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 1
                            imageKey: modelData
                            requestSize: 200
                            radius: Kirigami.Units.cornerRadius
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: page.narrow ? Qt.AlignTop : Qt.AlignVCenter
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    text: (page.mix.label || "Daily Mix").toUpperCase()
                    color: Kirigami.Theme.disabledTextColor
                    font.pointSize: Ui.smallFont.pointSize
                    font.weight: Font.Bold
                    font.letterSpacing: 0.8
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: page.mix.title || ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: (page.mix.touchstones || []).length > 0
                    text: "If you like " + (page.mix.touchstones || []).join(", ")
                    wrapMode: Text.Wrap
                    color: Kirigami.Theme.disabledTextColor
                }
                RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: page.mix.counts || ""; color: Kirigami.Theme.disabledTextColor }
                    Controls.Label { visible: page.lengthWords(page.mix.lengthSeconds) !== ""; text: "|"; color: Kirigami.Theme.disabledTextColor }
                    Controls.Label { visible: text !== ""; text: page.lengthWords(page.mix.lengthSeconds); color: Kirigami.Theme.disabledTextColor }
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    spacing: Kirigami.Units.smallSpacing
                    PlaySplitButton {
                        kind: "playlist"
                        hows: ["now", "next", "queue"]
                        enabled: page.rows.length > 0
                        onPlay: how => page.play(how)
                    }
                    Controls.Button {
                        text: "Save"
                        icon.name: "document-save"
                        enabled: page.rows.length > 0
                        onClicked: saveDialog.openFor(page.oid, page.mix.saveName || "")
                    }
                    Controls.ToolButton {
                        icon.name: "overflow-menu"
                        text: "More"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Router.window.openContextMenu("mix", page.oid, { context: "home", header: true, title: page.mix.title || "", image: page.mix.image || "" })
                    }
                }
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: page.current && !!page.mix.itemsError
            type: Kirigami.MessageType.Error
            text: page.mix.itemsError || ""
        }

        // Title, Artist, Album, Length.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: !page.narrow && page.rows.length > 0
            spacing: Kirigami.Units.largeSpacing
            Item { Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 3; text: "Title"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 2; text: "Artist"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 2; text: "Album"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 4.5; horizontalAlignment: Text.AlignRight; text: "Length"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Item { Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.gridUnit }
        }
        Kirigami.Separator { Layout.fillWidth: true; visible: !page.narrow && page.rows.length > 0 }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: page.rows
                delegate: ColumnLayout {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property bool playing: !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                    readonly property var artists: modelData.artists && modelData.artists.length > 0 ? modelData.artists
                        : (modelData.artist ? [{ key: "", name: modelData.artist }] : [])
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.ItemDelegate {
                        Layout.fillWidth: true
                        highlighted: entry.playing
                        enabled: modelData.available !== false
                        onPressed: hold.consumed = false
                        onClicked: if (!hold.consumed) page.playFrom(entry.index)
                        ContextTrigger {
                            id: hold
                            menuKind: "track"
                            menuOid: entry.modelData.oid || ""
                            menuHint: ({ context: "tracks", title: entry.modelData.title || "", subtitle: entry.modelData.artist || "", image: entry.modelData.image || "" })
                        }
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Item {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                Layout.alignment: Qt.AlignVCenter
                                NowPlayingBars { anchors.centerIn: parent; visible: entry.playing }
                                Kirigami.Icon {
                                    anchors.fill: parent
                                    visible: !entry.playing
                                    source: "media-playback-start"
                                    isMask: true
                                    color: Kirigami.Theme.highlightColor
                                }
                            }
                            CoverImage {
                                visible: page.narrow
                                Layout.preferredWidth: Kirigami.Units.iconSizes.large
                                Layout.preferredHeight: Kirigami.Units.iconSizes.large
                                imageKey: entry.modelData.image || ""
                                requestSize: 120
                            }
                            // Title with its marks.
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: page.narrow ? 1 : 3
                                spacing: 0
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Kirigami.Units.smallSpacing
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: (entry.modelData.title || "") + (entry.modelData.isLive ? " Live" : "")
                                        elide: Text.ElideRight
                                        color: entry.playing ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                                    }
                                    ExplicitTag { visible: !!entry.modelData.explicit }
                                    Kirigami.Icon { visible: !!entry.modelData.hasLyrics; source: "view-media-lyrics"; isMask: true; color: Kirigami.Theme.disabledTextColor; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                                    ServiceMark { visible: entry.modelData.source === "tidal"; service: "tidal"; size: Kirigami.Units.gridUnit * 0.9; color: Kirigami.Theme.disabledTextColor }
                                    Controls.Label { visible: entry.modelData.source === "qobuz" || entry.modelData.source === "kkbox"; text: entry.modelData.source === "qobuz" ? "Qobuz" : "KKBOX"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                                    Kirigami.Icon { visible: !!entry.modelData.banned; source: "dialog-cancel"; isMask: true; color: Kirigami.Theme.negativeTextColor; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                                    Kirigami.Icon { visible: !!entry.modelData.listenLater; source: "bookmark-new"; isMask: true; color: Kirigami.Theme.disabledTextColor; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                                    Kirigami.Icon { visible: !!entry.modelData.favorite; source: "emblem-favorite"; color: Kirigami.Theme.negativeTextColor; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                                }
                                LinkLine {
                                    Layout.fillWidth: true
                                    visible: page.narrow
                                    links: entry.artists
                                    kind: "artist"
                                    secondary: true
                                    font: Ui.smallFont
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                            }
                            LinkLine {
                                visible: !page.narrow
                                Layout.fillWidth: true
                                Layout.preferredWidth: 2
                                links: entry.artists
                                kind: "artist"
                                secondary: true
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                            LinkText {
                                visible: !page.narrow
                                Layout.fillWidth: true
                                Layout.preferredWidth: 2
                                text: entry.modelData.albumTitle || entry.modelData.detail || ""
                                href: entry.modelData.albumKey ? Router.href("album", entry.modelData.albumKey) : ""
                                baseColor: Kirigami.Theme.disabledTextColor
                            }
                            Controls.Label {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * (page.narrow ? 3.5 : 4.5)
                                horizontalAlignment: Text.AlignRight
                                text: entry.modelData.trailing || ""
                                color: Kirigami.Theme.disabledTextColor
                                font.features: { "tnum": 1 }
                            }
                            Controls.ToolButton {
                                id: more
                                icon.name: "overflow-menu"
                                text: "More"
                                display: Controls.AbstractButton.IconOnly
                                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                Controls.ToolTip.text: text
                                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                onClicked: Router.window.openContextMenu("track", entry.modelData.oid || "", { context: "tracks", title: entry.modelData.title || "", subtitle: entry.modelData.artist || "", image: entry.modelData.image || "" }, more)
                            }
                        }
                    }
                    Kirigami.Separator { Layout.fillWidth: true; opacity: 0.4 }
                }
            }
        }
    }
}
